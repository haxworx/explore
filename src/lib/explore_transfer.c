#define _GNU_SOURCE
#include "explore_transfer.h"

#include <Ecore_File.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

char *
explore_file_uri_encode(const char *path)
{
   static const char hex[] = "0123456789ABCDEF";
   const unsigned char *p;
   Eina_Strbuf *uri;
   Eina_Bool ok;

   if (!path || path[0] != '/') return NULL;
   uri = eina_strbuf_new();
   if (!uri) return NULL;
   ok = eina_strbuf_append(uri, "file://");
   for (p = (const unsigned char *)path; ok && *p; p++)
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

char *
explore_file_uri_decode(const char *text, size_t length)
{
   char *path, *output;
   const char *end;

   end = text + length;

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
        unsigned char c;

        c = *text;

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

typedef struct
{
   struct stat info;
   char relative[];
} Explore_Move_Entry;

static void
explore_transfer_clear_snapshot(Explore_Transfer *transfer)
{
   Explore_Move_Entry *entry;

   EINA_LIST_FREE(transfer->move_snapshot, entry) free(entry);
   transfer->move_root_length = 0;
}

void
explore_transfer_free(void *data)
{
   Explore_Transfer *transfer;
   Explore_Transfer_Source *source;

   transfer = data;

   if (--transfer->references) return;
   EINA_LIST_FREE(transfer->sources, source)
     {
        free(source->path);
        free(source);
     }
   free(transfer->directory);
   free(transfer->prepared_directory);
   free(transfer->partial_destination);
   explore_transfer_clear_snapshot(transfer);
   if (transfer->recovery)
     fprintf(stderr, "Explore: source data retained at %s\n", transfer->recovery);
   free(transfer->recovery);
   free(transfer);
}

Explore_Transfer *
explore_transfer_request(const char *uri_list, size_t length, const char *directory, Eina_Bool move)
{
   Explore_Transfer *transfer;
   const char *end;

   if (!uri_list || !length || length > 1024 * 1024 || !directory) return NULL;
   transfer = calloc(1, sizeof(*transfer));
   if (!transfer) return NULL;
   transfer->references = 1;
   atomic_init(&transfer->progress_items, 0);
   atomic_init(&transfer->bytes, 0);
   atomic_init(&transfer->file_bytes, 0);
   atomic_init(&transfer->file_size, 0);
   atomic_init(&transfer->current, NULL);
   atomic_init(&transfer->cancel, 0);
   transfer->directory = strdup(directory);
   transfer->move = move;
   end = uri_list + length;
   while (end > uri_list && !end[-1]) end--;
   while (uri_list < end)
     {
        const char *line;
        const char *last;
        char *path;
        Explore_Transfer_Source *source;

        line = memchr(uri_list, '\n', end - uri_list);
        last = line ? line : end;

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
        if (!path)
          {
             free(path);
             explore_transfer_free(transfer);
             return NULL;
          }
        source = calloc(1, sizeof(*source));
        if (source)
          {
             source->path = path;
             transfer->sources = eina_list_append(transfer->sources, source);
          }
        if (!source || eina_list_last_data_get(transfer->sources) != source)
          {
             free(source);
             free(path);
             explore_transfer_free(transfer);
             return NULL;
          }
        uri_list = line ? line + 1 : end;
     }
   if (transfer->directory && transfer->sources)
     {
        transfer->next = transfer->sources;
        transfer->refresh_next = transfer->sources;
        transfer->total = eina_list_count(transfer->sources);
        return transfer;
     }
   explore_transfer_free(transfer);
   return NULL;
}

static Eina_Bool
explore_transfer_cancelled(Explore_Transfer *transfer, Ecore_Thread *thread)
{
   return atomic_load_explicit(&transfer->cancel, memory_order_relaxed) || ecore_thread_check(thread);
}


void
explore_transfer_prepare(void *data, Ecore_Thread *thread)
{
   Explore_Transfer *transfer;
   Eina_List *node;
   Explore_Transfer_Source *source;
   Eina_Bool known_size;

   transfer = data;
   known_size = !transfer->move;
   transfer->prepared_directory = realpath(transfer->directory, NULL);
   if (!transfer->prepared_directory ||
       stat(transfer->prepared_directory, &transfer->destination_identity))
     {
        transfer->prepare_error = errno;
        return;
     }
   if (!S_ISDIR(transfer->destination_identity.st_mode))
     {
        transfer->prepare_error = ENOTDIR;
        return;
     }
   EINA_LIST_FOREACH(transfer->sources, node, source)
     {
        if (thread && explore_transfer_cancelled(transfer, thread))
          {
             transfer->prepare_error = ECANCELED;
             return;
          }
        if (lstat(source->path, &source->identity)) source->identity_error = errno;
        if (source->identity_error || !S_ISREG(source->identity.st_mode) ||
            source->identity.st_size < 0 ||
            (uint64_t)source->identity.st_size > UINT64_MAX - transfer->byte_total)
          known_size = EINA_FALSE;
        if (known_size) transfer->byte_total += source->identity.st_size;
     }
   if (!known_size) transfer->byte_total = 0;
}

void
explore_transfer_apply_preparation(Explore_Transfer *transfer)
{
   if (transfer->prepare_error || !transfer->prepared_directory) return;
   free(transfer->directory);
   transfer->directory = transfer->prepared_directory;
   transfer->prepared_directory = NULL;
}

Explore_Transfer *
explore_transfer_new(const char *uri_list, size_t length, const char *directory, Eina_Bool move)
{
   Explore_Transfer *transfer;

   transfer = explore_transfer_request(uri_list, length, directory, move);
   if (!transfer) return NULL;
   explore_transfer_prepare(transfer, NULL);
   if (transfer->prepare_error)
     {
        explore_transfer_free(transfer);
        return NULL;
     }
   explore_transfer_apply_preparation(transfer);
   return transfer;
}

static int
explore_transfer_data(int in, int out, Explore_Transfer *transfer, Ecore_Thread *thread)
{
   char buffer[128 * 1024];

   while (!explore_transfer_cancelled(transfer, thread))
     {
        ssize_t size;

        size = copy_file_range(in, NULL, out, NULL, 1024 * 1024, 0);

        if (size > 0)
          {
             atomic_fetch_add_explicit(&transfer->bytes, size, memory_order_relaxed);
             atomic_fetch_add_explicit(&transfer->file_bytes, size, memory_order_relaxed);
             continue;
          }
        if (!size) return 0;
        if (errno == EINTR) continue;
        if (errno != EXDEV && errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP)
          return errno;
        break;
     }
   while (!explore_transfer_cancelled(transfer, thread))
     {
        ssize_t offset;
        ssize_t size;

        size = read(in, buffer, sizeof(buffer));

        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) return size ? errno : 0;
        for (offset = 0; offset < size;)
          {
             ssize_t written;

             written = write(out, buffer + offset, size - offset);

             if (written < 0 && errno == EINTR) continue;
             if (written <= 0) return written ? errno : EIO;
             offset += written;
             atomic_fetch_add_explicit(&transfer->bytes, written, memory_order_relaxed);
             atomic_fetch_add_explicit(&transfer->file_bytes, written, memory_order_relaxed);
          }
     }
   return ECANCELED;
}

static int
explore_transfer_regular(const char *source, const char *target, Explore_Transfer *transfer, Ecore_Thread *thread)
{
   int in, out, error;
   struct stat info;

   error = 0;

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

             atomic_store(&transfer->file_bytes, 0);
             if (source == atomic_load(&transfer->current))
               atomic_store(&transfer->file_size, info.st_size);
             error = explore_transfer_data(in, out, transfer, thread);
             if (!error && (fchmod(out, info.st_mode & 0777) || futimens(out, times)))
               error = errno;
             if (close(out) && !error) error = errno;
          }
     }
   close(in);
   return error;
}

static int explore_transfer_tree(const char *source, const char *target, Explore_Transfer *transfer, Ecore_Thread *thread);

static int
explore_transfer_directory(const char *source, const char *target, const struct stat *info,
                           Explore_Transfer *transfer, Ecore_Thread *thread)
{
   int fd, error;
   DIR *dir;
   struct dirent *entry;

   error = 0;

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
        char *child, *output;

        child = NULL;
        output = NULL;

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
             error = explore_transfer_tree(child, output, transfer, thread);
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

static Eina_Bool
explore_transfer_record_source(Explore_Transfer *transfer, const char *source, const struct stat *info)
{
   Explore_Move_Entry *entry;
   const char *relative;
   size_t length;

   if (!transfer->move_root_length) return EINA_TRUE;
   relative = source + transfer->move_root_length;
   length = strlen(relative) + 1;
   entry = malloc(sizeof(*entry) + length);
   if (!entry) return EINA_FALSE;
   entry->info = *info;
   memcpy(entry->relative, relative, length);
   transfer->move_snapshot = eina_list_append(transfer->move_snapshot, entry);
   if (eina_list_last_data_get(transfer->move_snapshot) == entry) return EINA_TRUE;
   free(entry);
   return EINA_FALSE;
}

static int
explore_transfer_tree(const char *source, const char *target, Explore_Transfer *transfer, Ecore_Thread *thread)
{
   struct stat info;

   if (explore_transfer_cancelled(transfer, thread)) return ECANCELED;
   if (lstat(source, &info)) return errno;
   if (transfer->move_root_length)
     {
        ssize_t attributes;

        /* The staged copy must retain everything before we discard the source. */
        if (info.st_uid != geteuid() || info.st_gid != getegid() ||
            info.st_mode & (S_ISUID | S_ISGID | S_ISVTX) ||
            (S_ISREG(info.st_mode) &&
             (info.st_nlink > 1 ||
              (info.st_size > 0 && info.st_blocks < (info.st_size - 1) / 512 + 1))))
          return ENOTSUP;
        attributes = llistxattr(source, NULL, 0);
        if (attributes > 0) return ENOTSUP;
        if (attributes < 0 && errno != ENOTSUP) return errno;
     }
   if (!explore_transfer_record_source(transfer, source, &info)) return ENOMEM;
   if (S_ISREG(info.st_mode)) return explore_transfer_regular(source, target, transfer, thread);
   if (S_ISDIR(info.st_mode))
     return explore_transfer_directory(source, target, &info, transfer, thread);
   if (S_ISLNK(info.st_mode))
     {
        char link[PATH_MAX];
        ssize_t size;

        size = readlink(source, link, sizeof(link) - 1);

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
                      Explore_Transfer *transfer, Ecore_Thread *thread)
{
   char *temporary, *payload;
   int error;

   payload = NULL;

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
        error = explore_transfer_tree(source, payload, transfer, thread);
        if (!error && explore_transfer_cancelled(transfer, thread)) error = ECANCELED;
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
   const char *slash;
   char *directory;
   int error;

   slash = strrchr(path, '/');
   error = 0;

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
explore_transfer_verify_staged(const Explore_Transfer *transfer, const char *payload,
                               const char *destination)
{
   const Eina_List *node;
   const Explore_Move_Entry *entry;
   struct stat current;
   char *path;
   int error;
   ssize_t attributes;
   Eina_Bool changed;

   EINA_LIST_FOREACH(transfer->move_snapshot, node, entry)
     {
        if (asprintf(&path, "%s%s", payload, entry->relative) < 0) return ENOMEM;
        error = lstat(path, &current) ? errno : 0;
        if (!error)
          {
             attributes = llistxattr(path, NULL, 0);
             if (attributes > 0) error = ESTALE;
             else if (attributes < 0 && errno != ENOTSUP) error = errno;
          }
        free(path);
        if (error) return error;
        changed = current.st_dev != entry->info.st_dev || current.st_ino != entry->info.st_ino ||
          current.st_mode != entry->info.st_mode || current.st_size != entry->info.st_size ||
          current.st_uid != entry->info.st_uid || current.st_gid != entry->info.st_gid ||
          current.st_nlink != entry->info.st_nlink ||
          current.st_mtim.tv_sec != entry->info.st_mtim.tv_sec ||
          current.st_mtim.tv_nsec != entry->info.st_mtim.tv_nsec;
        /* Moving the top-level entry changes its ctime. Descendant ctimes must still match. */
        if (changed || (*entry->relative &&
            (current.st_ctim.tv_sec != entry->info.st_ctim.tv_sec ||
             current.st_ctim.tv_nsec != entry->info.st_ctim.tv_nsec))) return ESTALE;

        if (asprintf(&path, "%s%s", destination, entry->relative) < 0) return ENOMEM;
        error = lstat(path, &current) ? errno : 0;
        if (!error)
          {
             attributes = llistxattr(path, NULL, 0);
             if (attributes > 0) error = ENOTSUP;
             else if (attributes < 0 && errno != ENOTSUP) error = errno;
          }
        free(path);
        if (error) return error;
        if (current.st_mode != entry->info.st_mode || current.st_uid != entry->info.st_uid ||
            current.st_gid != entry->info.st_gid ||
            (S_ISREG(current.st_mode) && current.st_size != entry->info.st_size))
          return ENOTSUP;
     }
   return 0;
}

static char *
explore_transfer_recovery_directory(void)
{
   const char *state, *home;
   char *directory;

   state = getenv("XDG_STATE_HOME");
   home = getenv("HOME");
   if (state && state[0] == '/')
     {
        if (asprintf(&directory, "%s/explore/move-recovery", state) >= 0) return directory;
     }
   else if (home && home[0] == '/' &&
            asprintf(&directory, "%s/.local/state/explore/move-recovery", home) >= 0)
     return directory;
   errno = ENOENT;
   return NULL;
}

static int
explore_transfer_record_recovery(const char *source, const char *destination,
                                 const char *payload, char **record)
{
   char *directory, *path, *from, *to, *staged;
   int dir_fd, fd, error;

   directory = explore_transfer_recovery_directory();
   if (!directory) return errno;
   if (!ecore_file_mkpath(directory))
     {
        free(directory);
        return EIO;
     }
   dir_fd = open(directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
   if (dir_fd < 0)
     {
        error = errno;
        free(directory);
        return error;
     }
   path = NULL;
   from = explore_file_uri_encode(source);
   to = explore_file_uri_encode(destination);
   staged = explore_file_uri_encode(payload);
   error = ENOMEM;
   if (from && to && staged && asprintf(&path, "%s/move-XXXXXX", directory) >= 0)
     {
        fd = mkostemp(path, O_CLOEXEC);
        if (fd < 0) error = errno;
        else
          {
             error = 0;
             if (dprintf(fd, "Original: %sDestination: %sStaged original: %s", from, to, staged) < 0 ||
                 fsync(fd) || syncfs(dir_fd))
               error = errno ? errno : EIO;
             if (close(fd) && !error) error = errno;
             if (error) unlink(path);
          }
     }
   close(dir_fd);
   free(directory);
   free(from);
   free(to);
   free(staged);
   if (error) free(path);
   else *record = path;
   return error;
}

char *
explore_transfer_recovery_summary(void)
{
   char *directory;
   DIR *dir;
   struct dirent *entry;
   Eina_Strbuf *summary;
   int fd;
   struct stat info;
   char record[PATH_MAX * 9 + 128];
   ssize_t length;

   directory = explore_transfer_recovery_directory();
   if (!directory) return NULL;
   dir = opendir(directory);
   if (!dir)
     {
        free(directory);
        return NULL;
     }
   summary = eina_strbuf_new();
   if (summary)
     while (eina_strbuf_length_get(summary) < 65536 && (entry = readdir(dir)))
       {
          if (strncmp(entry->d_name, "move-", 5)) continue;
          fd = openat(dirfd(dir), entry->d_name, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
          if (fd < 0) continue;
          length = 0;
          if (!fstat(fd, &info) && S_ISREG(info.st_mode) && info.st_uid == geteuid() &&
              info.st_size > 0 && (uintmax_t)info.st_size < sizeof(record))
            length = read(fd, record, sizeof(record) - 1);
          close(fd);
          if (length <= 0 || memchr(record, '\0', length)) continue;
          if (!eina_strbuf_length_get(summary))
            eina_strbuf_append(summary, "An interrupted cross-volume move may have left an extra copy. "
                               "Check these locations before removing either copy.\n\n");
          eina_strbuf_append_length(summary, record, length);
          eina_strbuf_append_char(summary, '\n');
       }
   closedir(dir);
   if (!summary)
     {
        free(directory);
        return NULL;
     }
   if (eina_strbuf_length_get(summary))
     {
        eina_strbuf_append_printf(summary, "\nRecovery records: %s", directory);
        free(directory);
        return eina_strbuf_release(summary);
     }
   free(directory);
   eina_strbuf_free(summary);
   return NULL;
}

static int
explore_transfer_move_cross_device(const char *source, const char *destination,
                                   const char *directory, const struct stat *identity,
                                   Explore_Transfer *transfer, Ecore_Thread *thread)
{
   const char *basename;
   char *temporary, *payload, *record;
   struct stat current;
   int error, fd;

   record = NULL;
   basename = strrchr(source, '/');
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
        transfer->move_root_length = strlen(source);
        error = explore_transfer_copy(source, destination, directory, transfer, thread);
        if (!error)
          {
             fd = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
             if (fd < 0) error = errno;
             else
               {
                  /* Flush the destination filesystem, including the published name. */
                  if (fstat(fd, &current)) error = errno;
                  else if (current.st_dev != transfer->destination_identity.st_dev ||
                           current.st_ino != transfer->destination_identity.st_ino)
                    error = ESTALE;
                  else if (syncfs(fd)) error = errno;
                  close(fd);
               }
             if (!error && explore_transfer_cancelled(transfer, thread)) error = ECANCELED;
             if (!error && (lstat(source, &current) || current.st_dev != identity->st_dev ||
                 current.st_ino != identity->st_ino ||
                 current.st_ctim.tv_sec != identity->st_ctim.tv_sec ||
                 current.st_ctim.tv_nsec != identity->st_ctim.tv_nsec))
               error = ESTALE;
             if (!error) error = explore_transfer_record_recovery(source, destination, payload, &record);
             if (!error && explore_transfer_cancelled(transfer, thread)) error = ECANCELED;
             if (!error && renameat2(AT_FDCWD, source, AT_FDCWD, payload, RENAME_NOREPLACE))
               error = errno;
             if (!error)
               {
                  error = explore_transfer_verify_staged(transfer, payload, destination);
                  if (error)
                    {
                       if (renameat2(AT_FDCWD, payload, AT_FDCWD, source, RENAME_NOREPLACE))
                         transfer->recovery = strdup(payload);
                       else transfer->recovery = strdup(source);
                    }
                  else
                    {
                       error = explore_remove_tree(payload);
                       if (error) transfer->recovery = strdup(payload);
                    }
               }
             if (error) transfer->partial_destination = strdup(destination);
          }
        explore_transfer_clear_snapshot(transfer);
        free(payload);
     }
   if (!rmdir(temporary) && record)
     {
        /* Keep the record until removal of the staging name is durable. */
        *strrchr(temporary, '/') = '\0';
        fd = open(*temporary ? temporary : "/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd >= 0)
          {
             if (!fsync(fd)) unlink(record);
             close(fd);
          }
     }
   free(record);
   free(temporary);
   return error;
}

static int
explore_transfer_one(const Explore_Transfer_Source *entry, const char *directory,
                     Explore_Transfer *transfer, Ecore_Thread *thread)
{
   const char *source, *basename;
   Eina_Bool move, keep_both;
   char *destination;
   int error;
   struct stat info;

   error = 0;

   source = entry->path;
   basename = strrchr(source, '/');
   move = transfer->move;
   keep_both = transfer->keep_both;
   if (entry->identity_error) return entry->identity_error;
   if (!basename || !basename[1] || !strcmp(basename + 1, ".") ||
       !strcmp(basename + 1, "..")) return EINVAL;
   if (lstat(source, &info)) return errno;
   if (info.st_dev != entry->identity.st_dev || info.st_ino != entry->identity.st_ino ||
       info.st_ctim.tv_sec != entry->identity.st_ctim.tv_sec ||
       info.st_ctim.tv_nsec != entry->identity.st_ctim.tv_nsec) return ESTALE;
   if (S_ISDIR(info.st_mode))
     {
        char *canonical;
        size_t length;

        canonical = realpath(source, NULL);

        if (!canonical) return errno;
        length = strlen(canonical);
        if (!strncmp(canonical, directory, length) &&
            (!directory[length] || directory[length] == '/'))
          error = EINVAL;
        free(canonical);
        if (error) return error;
     }
   const char *extension;
   unsigned int suffix;
   int stem, available;

   basename++;
   extension = strrchr(basename, '.');
   if (!extension || extension == basename || strlen(extension) > NAME_MAX - 8)
     extension = basename + strlen(basename);
   stem = extension - basename;
   /* Reserve space for a numeric suffix and keep a UTF-8 character intact at the cut. */
   available = NAME_MAX - 7 - strlen(extension);
   if (stem > available)
     {
        stem = available;
        while (stem > 0 && ((unsigned char)basename[stem] & 0xc0) == 0x80) stem--;
     }
   for (suffix = keep_both ? 1 : 0; suffix < 10000; suffix++)
     {
        if ((!suffix && asprintf(&destination, "%s/%s", directory, basename) < 0) ||
            (suffix && asprintf(&destination, "%s/%.*s (%u)%s", directory,
                               stem, basename, suffix, extension) < 0))
          return ENOMEM;
        error = 0;
        if (move && !strcmp(source, destination)) error = EALREADY;
        else if (!lstat(destination, &info)) error = EEXIST;
        else if (errno != ENOENT) error = errno;
        else if (!move)
          error = explore_transfer_copy(source, destination, directory, transfer, thread);
        else if (renameat2(AT_FDCWD, source, AT_FDCWD, destination, RENAME_NOREPLACE))
          {
             error = errno;
             if (error == EXDEV)
               error = explore_transfer_move_cross_device(source, destination, directory, &entry->identity,
                                                       transfer, thread);
          }
        free(destination);
        if (error != EEXIST || !keep_both || transfer->recovery) return error;
     }
   return EEXIST;
}

void
explore_transfer_run(void *data, Ecore_Thread *thread)
{
   Explore_Transfer *transfer;
   char *directory;
   Explore_Transfer_Source *source;
   struct stat info;

   transfer = data;

   transfer->error = transfer->prepare_error;
   transfer->failed = NULL;
   if (transfer->error) return;
   directory = realpath(transfer->directory, NULL);
   if (!directory)
     {
        transfer->error = errno;
        return;
     }
   if (stat(directory, &info)) transfer->error = errno;
   else if (!S_ISDIR(info.st_mode)) transfer->error = ENOTDIR;
   else if (info.st_dev != transfer->destination_identity.st_dev ||
            info.st_ino != transfer->destination_identity.st_ino) transfer->error = ESTALE;
   while (!transfer->error && transfer->next)
     {
        if (explore_transfer_cancelled(transfer, thread))
          {
             transfer->error = ECANCELED;
             break;
          }
        source = eina_list_data_get(transfer->next);
        atomic_store(&transfer->current, source->path);
        atomic_store(&transfer->file_bytes, 0);
        atomic_store(&transfer->file_size, 0);
        transfer->error = explore_transfer_one(source, directory, transfer, thread);
        transfer->keep_both = EINA_FALSE;
        if (transfer->error == EALREADY)
          {
             transfer->skipped++;
             transfer->error = 0;
          }
        else if (transfer->error) transfer->failed = source->path;
        else
          {
             transfer->completed++;
             source->completed = EINA_TRUE;
          }
        if (!transfer->error)
          {
             transfer->next = eina_list_next(transfer->next);
             atomic_store(&transfer->progress_items, transfer->completed + transfer->skipped);
          }
     }
   atomic_store(&transfer->current, NULL);
   free(directory);
}
