#define _GNU_SOURCE
#include "explore_transfer.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

char *
explore_file_uri_encode(const char *path)
{
   static const char hex[] = "0123456789ABCDEF";
   Eina_Strbuf *uri;
   Eina_Bool ok;

   if (!path || path[0] != '/') return NULL;
   uri = eina_strbuf_new();
   if (!uri) return NULL;
   ok = eina_strbuf_append(uri, "file://");
   for (const unsigned char *p = (const unsigned char *)path; ok && *p; p++)
     {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || strchr("/-._~", *p))
          ok = eina_strbuf_append_char(uri, *p);
        else
          {
             char encoded[] = { '%', hex[*p >> 4], hex[*p & 15] };

             ok = eina_strbuf_append_length(uri, encoded, sizeof(encoded));
          }
     }
   if (!ok || !eina_strbuf_append(uri, "\r\n"))
     {
        eina_strbuf_free(uri);
        return NULL;
     }
   return eina_strbuf_release(uri);
}

static int
explore_uri_hex(unsigned char c)
{
   if (c >= '0' && c <= '9') return c - '0';
   if (c >= 'a' && c <= 'f') return c - 'a' + 10;
   if (c >= 'A' && c <= 'F') return c - 'A' + 10;
   return -1;
}

static char *
explore_file_uri_decode(const char *text, size_t length)
{
   char *path, *output;
   const char *end = text + length;

   if (length < 6 || memcmp(text, "file:", 5)) return NULL;
   text += 5;
   if (end - text >= 2 && text[0] == '/' && text[1] == '/')
     {
        text += 2;
        if (end - text >= 10 && !memcmp(text, "localhost/", 10)) text += 9;
     }
   if (text == end || *text != '/') return NULL;
   path = malloc(end - text + 1);
   if (!path) return NULL;
   output = path;
   for (; text < end; text++)
     {
        unsigned char c = *text;

        if (c == '%')
          {
             int high, low;

             if (end - text < 3) goto invalid;
             high = explore_uri_hex(text[1]);
             low = explore_uri_hex(text[2]);
             if (high < 0 || low < 0) goto invalid;
             c = (high << 4) | low;
             text += 2;
          }
        if (!c) goto invalid;
        *output++ = c;
     }
   while (output > path + 1 && output[-1] == '/') output--;
   *output = '\0';
   return path;

invalid:
   free(path);
   return NULL;
}

void
explore_transfer_free(void *data)
{
   Explore_Transfer *transfer = data;
   char *path;

   EINA_LIST_FREE(transfer->sources, path) free(path);
   free(transfer->directory);
   if (transfer->recovery)
     fprintf(stderr, "Explore: source data retained at %s\n", transfer->recovery);
   free(transfer->recovery);
   free(transfer);
}

Explore_Transfer *
explore_transfer_new(const char *uri_list, size_t length, const char *directory, Eina_Bool move)
{
   Explore_Transfer *transfer;
   const char *end;

   if (!uri_list || !length || length > 1024 * 1024 || !directory) return NULL;
   transfer = calloc(1, sizeof(*transfer));
   if (!transfer) return NULL;
   transfer->directory = strdup(directory);
   transfer->move = move;
   end = uri_list + length;
   while (end > uri_list && !end[-1]) end--;
   while (uri_list < end)
     {
        const char *line = memchr(uri_list, '\n', end - uri_list);
        const char *last = line ? line : end;
        char *path;

        if (last > uri_list && last[-1] == '\r') last--;
        if (last == uri_list || *uri_list == '#')
          {
             uri_list = line ? line + 1 : end;
             continue;
          }
        /* EFL decodes text/uri-list into absolute paths on X11. */
        if (*uri_list == '/' && !memchr(uri_list, '\0', last - uri_list))
          {
             while (last > uri_list + 1 && last[-1] == '/') last--;
             path = strndup(uri_list, last - uri_list);
          }
        else path = explore_file_uri_decode(uri_list, last - uri_list);
        if (!path || eina_list_count(transfer->sources) >= 512)
          {
             free(path);
             explore_transfer_free(transfer);
             return NULL;
          }
        transfer->sources = eina_list_append(transfer->sources, path);
        if (eina_list_last_data_get(transfer->sources) != path)
          {
             free(path);
             explore_transfer_free(transfer);
             return NULL;
          }
        uri_list = line ? line + 1 : end;
     }
   if (transfer->directory && transfer->sources) return transfer;
   explore_transfer_free(transfer);
   return NULL;
}

static int
explore_transfer_data(int in, int out, Ecore_Thread *thread)
{
   char buffer[128 * 1024];

   while (!ecore_thread_check(thread))
     {
        ssize_t size = copy_file_range(in, NULL, out, NULL, 1024 * 1024, 0);

        if (size > 0) continue;
        if (!size) return 0;
        if (errno == EINTR) continue;
        if (errno != EXDEV && errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP)
          return errno;
        break;
     }
   while (!ecore_thread_check(thread))
     {
        ssize_t size = read(in, buffer, sizeof(buffer));

        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) return size ? errno : 0;
        for (ssize_t offset = 0; offset < size;)
          {
             ssize_t written = write(out, buffer + offset, size - offset);

             if (written < 0 && errno == EINTR) continue;
             if (written <= 0) return written ? errno : EIO;
             offset += written;
          }
     }
   return ECANCELED;
}

static int
explore_transfer_regular(const char *source, const char *target, Ecore_Thread *thread)
{
   int in, out, error = 0;
   struct stat info;

   in = open(source, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
   if (in < 0) return errno;
   if (fstat(in, &info)) error = errno;
   else if (!S_ISREG(info.st_mode)) error = ESTALE;
   else
     {
        out = open(target, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (out < 0) error = errno;
        else
          {
             const struct timespec times[] = { info.st_atim, info.st_mtim };

             error = explore_transfer_data(in, out, thread);
             if (!error && (fchmod(out, info.st_mode & 0777) || futimens(out, times)))
               error = errno;
             if (close(out) && !error) error = errno;
          }
     }
   close(in);
   return error;
}

static int explore_transfer_tree(const char *source, const char *target, Ecore_Thread *thread);

static int
explore_transfer_directory(const char *source, const char *target, const struct stat *info,
                           Ecore_Thread *thread)
{
   int fd, error = 0;
   DIR *dir;
   struct dirent *entry;

   fd = open(source, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
   if (fd < 0) return errno;
   dir = fdopendir(fd);
   if (!dir)
     {
        error = errno;
        close(fd);
        return error;
     }
   if (mkdir(target, 0700)) error = errno;
   while (!error)
     {
        char *child = NULL, *output = NULL;

        errno = 0;
        entry = readdir(dir);
        if (!entry)
          {
             error = errno;
             break;
          }
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (asprintf(&child, "%s/%s", source, entry->d_name) < 0)
          error = ENOMEM;
        else if (asprintf(&output, "%s/%s", target, entry->d_name) < 0)
          error = ENOMEM;
        else
          {
             error = explore_transfer_tree(child, output, thread);
             free(output);
          }
        free(child);
     }
   closedir(dir);
   if (!error)
     {
        const struct timespec times[] = { info->st_atim, info->st_mtim };

        if (chmod(target, info->st_mode & 0777) || utimensat(AT_FDCWD, target, times, 0))
          error = errno;
     }
   return error;
}

static int
explore_transfer_tree(const char *source, const char *target, Ecore_Thread *thread)
{
   struct stat info;

   if (ecore_thread_check(thread)) return ECANCELED;
   if (lstat(source, &info)) return errno;
   if (S_ISREG(info.st_mode)) return explore_transfer_regular(source, target, thread);
   if (S_ISDIR(info.st_mode)) return explore_transfer_directory(source, target, &info, thread);
   if (S_ISLNK(info.st_mode))
     {
        char link[PATH_MAX];
        ssize_t size = readlink(source, link, sizeof(link) - 1);

        if (size < 0) return errno;
        if ((size_t)size == sizeof(link) - 1) return ENAMETOOLONG;
        link[size] = '\0';
        if (symlink(link, target)) return errno;
        return 0;
     }
   return ENOTSUP;
}

static int
explore_transfer_cleanup(const char *path, const struct stat *info EINA_UNUSED,
                         int type EINA_UNUSED, struct FTW *position EINA_UNUSED)
{
   return remove(path);
}

static int
explore_transfer_cleanup_permissions(const char *path, const struct stat *info,
                                     int type, struct FTW *position EINA_UNUSED)
{
   if (type == FTW_D || type == FTW_DNR) chmod(path, info->st_mode | S_IRWXU);
   return 0;
}

static int
explore_transfer_copy(const char *source, const char *destination, const char *directory,
                      Ecore_Thread *thread)
{
   char *temporary, *payload = NULL;
   int error;

   if (asprintf(&temporary, "%s/.explore-transfer-XXXXXX", directory) < 0) return ENOMEM;
   if (!mkdtemp(temporary))
     {
        error = errno;
        free(temporary);
        return error;
     }
   if (asprintf(&payload, "%s/item", temporary) < 0)
     error = ENOMEM;
   else
     {
        error = explore_transfer_tree(source, payload, thread);
        if (!error && ecore_thread_check(thread)) error = ECANCELED;
        if (!error && renameat2(AT_FDCWD, payload, AT_FDCWD, destination, RENAME_NOREPLACE))
          error = errno;
        free(payload);
     }
   if (error) nftw(temporary, explore_transfer_cleanup_permissions, 32, FTW_PHYS);
   nftw(temporary, explore_transfer_cleanup, 32, FTW_DEPTH | FTW_PHYS);
   free(temporary);
   return error;
}

static __thread uint64_t explore_transfer_source_mount;

static int
explore_transfer_remove_original(const char *path, const struct stat *info,
                                 int type, struct FTW *position)
{
   struct statx identity;

   if (statx(AT_FDCWD, path, AT_SYMLINK_NOFOLLOW, STATX_MNT_ID, &identity)) return -1;
   if (!(identity.stx_mask & STATX_MNT_ID) || identity.stx_mnt_id != explore_transfer_source_mount)
     {
        errno = EXDEV;
        return -1;
     }
   return explore_transfer_cleanup(path, info, type, position);
}

int
explore_remove_tree(const char *path)
{
   struct statx item, parent;
   const char *slash = strrchr(path, '/');
   char *directory;
   int error = 0;

   if (path[0] != '/' || !slash || !slash[1] ||
       !strcmp(slash + 1, ".") || !strcmp(slash + 1, "..")) return EINVAL;
   if (statx(AT_FDCWD, path, AT_SYMLINK_NOFOLLOW, STATX_TYPE | STATX_MNT_ID, &item))
     return errno;
   if (!S_ISDIR(item.stx_mode)) return unlink(path) ? errno : 0;

   directory = slash == path ? strdup("/") : strndup(path, slash - path);
   if (!directory) return ENOMEM;
   if (statx(AT_FDCWD, directory, 0, STATX_MNT_ID, &parent)) error = errno;
   else if (!(item.stx_mask & parent.stx_mask & STATX_MNT_ID)) error = ENOTSUP;
   else if (item.stx_mnt_id != parent.stx_mnt_id) error = EBUSY;
   free(directory);
   if (error) return error;

   explore_transfer_source_mount = item.stx_mnt_id;
   if (nftw(path, explore_transfer_remove_original, 32, FTW_DEPTH | FTW_PHYS | FTW_MOUNT))
     return errno ? errno : EIO;
   return 0;
}

static int
explore_transfer_move_cross_device(const char *source, const char *destination,
                                   const char *directory, Ecore_Thread *thread,
                                   char **recovery)
{
   const char *basename = strrchr(source, '/');
   char *temporary, *payload;
   int error;

   if (asprintf(&temporary, "%.*s/.explore-move-XXXXXX", (int)(basename - source), source) < 0)
     return ENOMEM;
   if (!mkdtemp(temporary))
     {
        error = errno;
        free(temporary);
        return error;
     }
   if (asprintf(&payload, "%s/item", temporary) < 0)
     error = ENOMEM;
   else
     {
        if (renameat2(AT_FDCWD, source, AT_FDCWD, payload, RENAME_NOREPLACE))
          error = errno;
        else
          {
             error = explore_transfer_copy(payload, destination, directory, thread);
             if (error)
               {
                  if (renameat2(AT_FDCWD, payload, AT_FDCWD, source, RENAME_NOREPLACE))
                    *recovery = strdup(payload);
               }
             else
               {
                  error = explore_remove_tree(payload);
                  if (error) *recovery = strdup(payload);
               }
          }
        free(payload);
     }
   rmdir(temporary);
   free(temporary);
   return error;
}

static int
explore_transfer_one(const char *source, const char *directory, Eina_Bool move,
                     Ecore_Thread *thread, char **recovery)
{
   const char *basename = strrchr(source, '/');
   char *destination;
   int error = 0;
   struct stat info;

   if (!basename || !basename[1] || !strcmp(basename + 1, ".") ||
       !strcmp(basename + 1, "..")) return EINVAL;
   if (lstat(source, &info)) return errno;
   if (S_ISDIR(info.st_mode))
     {
        char *canonical = realpath(source, NULL);
        size_t length;

        if (!canonical) return errno;
        length = strlen(canonical);
        if (!strncmp(canonical, directory, length) &&
            (!directory[length] || directory[length] == '/'))
          error = EINVAL;
        free(canonical);
        if (error) return error;
     }
   if (asprintf(&destination, "%s/%s", directory, basename + 1) < 0) return ENOMEM;
   if (!lstat(destination, &info)) error = EEXIST;
   else if (errno != ENOENT) error = errno;
   else if (!move) error = explore_transfer_copy(source, destination, directory, thread);
   else if (renameat2(AT_FDCWD, source, AT_FDCWD, destination, RENAME_NOREPLACE))
     {
        error = errno;
        if (error == EXDEV)
          error = explore_transfer_move_cross_device(source, destination, directory,
                                                     thread, recovery);
     }
   free(destination);
   return error;
}

void
explore_transfer_run(void *data, Ecore_Thread *thread)
{
   Explore_Transfer *transfer = data;
   char *directory = realpath(transfer->directory, NULL);
   Eina_List *node;
   const char *source;
   struct stat info;

   if (!directory)
     {
        transfer->error = errno;
        return;
     }
   if (stat(directory, &info)) transfer->error = errno;
   else if (!S_ISDIR(info.st_mode)) transfer->error = ENOTDIR;
   if (!transfer->error)
     EINA_LIST_FOREACH(transfer->sources, node, source)
       {
          if (ecore_thread_check(thread))
            {
               transfer->error = ECANCELED;
               break;
            }
          transfer->error = explore_transfer_one(source, directory, transfer->move,
                                                  thread, &transfer->recovery);
          if (transfer->error)
            {
               transfer->failed = source;
               break;
            }
          transfer->completed++;
       }
   free(directory);
}
