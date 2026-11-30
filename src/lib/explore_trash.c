#define _GNU_SOURCE
#include "explore_trash.h"
#include "explore_transfer.h"

#include <Ecore_File.h>
#include <Efreet.h>
#include <errno.h>
#include <fcntl.h>
#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static Eina_Bool
explore_trash_directory(const char *path, Eina_Bool create, mode_t disallowed)
{
   struct stat info;

   if (create && mkdir(path, 0700) && errno != EEXIST) return EINA_FALSE;
   return !lstat(path, &info) && S_ISDIR(info.st_mode) &&
          info.st_uid == getuid() && !(info.st_mode & disallowed);
}

static Eina_Bool
explore_trash_ready(const char *root, Eina_Bool create, Eina_Bool home)
{
   char *files, *info;
   Eina_Bool ready;
   /* The home trash may already exist with standard directory permissions. */
   mode_t disallowed = home ? 0022 : 0077;

   if (!explore_trash_directory(root, create, disallowed)) return EINA_FALSE;
   if (asprintf(&files, "%s/files", root) < 0) return EINA_FALSE;
   if (asprintf(&info, "%s/info", root) < 0)
     {
        free(files);
        return EINA_FALSE;
     }
   ready = explore_trash_directory(files, create, disallowed) &&
           explore_trash_directory(info, create, disallowed);
   free(files);
   free(info);
   return ready;
}

static char *
explore_trash_home(Eina_Bool create)
{
   const char *data;
   char *root;

   data = efreet_data_home_get();
   if (!data || (create && !ecore_file_mkpath(data)) ||
       asprintf(&root, "%s/Trash", data) < 0) return NULL;
   return root;
}

static char *
explore_trash_volume(const char *mount, Eina_Bool shared, Eina_Bool create)
{
   char *parent, *root;
   struct stat info;

   if (shared)
     {
        if (asprintf(&parent, "%s%s.Trash", mount, !strcmp(mount, "/") ? "" : "/") < 0)
          return NULL;
        root = NULL;
        if (!lstat(parent, &info) && S_ISDIR(info.st_mode) && (info.st_mode & S_ISVTX))
          {
             if (asprintf(&root, "%s/%u", parent, (unsigned int)getuid()) < 0) root = NULL;
          }
        free(parent);
     }
   else if (asprintf(&root, "%s%s.Trash-%u", mount, !strcmp(mount, "/") ? "" : "/",
                     (unsigned int)getuid()) < 0) root = NULL;

   if (root && !explore_trash_ready(root, create, EINA_FALSE))
     {
        free(root);
        root = NULL;
     }
   return root;
}

static Eina_Bool
explore_path_below(const char *path, const char *parent)
{
   size_t length;

   length = strlen(parent);
   return !strncmp(path, parent, length) && (length == 1 || path[length] == '/');
}

static char *
explore_trash_mount(const char *path, dev_t device)
{
   FILE *mounts;
   struct mntent *entry;
   struct mntent record;
   char buffer[8192];
   struct stat info;
   char *best, *copy;
   size_t length;

   mounts = setmntent("/proc/self/mounts", "r");
   if (!mounts) return NULL;
   best = NULL;
   length = 0;
   while ((entry = getmntent_r(mounts, &record, buffer, sizeof(buffer))))
     if (strlen(entry->mnt_dir) > length && explore_path_below(path, entry->mnt_dir) &&
         !stat(entry->mnt_dir, &info) && info.st_dev == device)
       {
          copy = strdup(entry->mnt_dir);
          if (!copy) break;
          free(best);
          best = copy;
          length = strlen(best);
       }
   endmntent(mounts);
   return best;
}

static Eina_List *
explore_trash_root_add(Eina_List *roots, char *root)
{
   const Eina_List *node;
   const char *value;

   if (!root) return roots;
   EINA_LIST_FOREACH(roots, node, value)
     if (!strcmp(value, root))
       {
          free(root);
          return roots;
       }
   roots = eina_list_append(roots, root);
   if (eina_list_last_data_get(roots) != root) free(root);
   return roots;
}

Eina_List *
explore_trash_roots(void)
{
   Eina_List *roots;
   char *home;
   FILE *mounts;
   struct mntent *entry;
   struct mntent record;
   char buffer[8192];

   roots = NULL;
   home = explore_trash_home(EINA_FALSE);
   if (home && explore_trash_ready(home, EINA_FALSE, EINA_TRUE))
     roots = explore_trash_root_add(roots, home);
   else free(home);
   mounts = setmntent("/proc/self/mounts", "r");
   if (!mounts) return roots;
   while ((entry = getmntent_r(mounts, &record, buffer, sizeof(buffer))))
     {
        roots = explore_trash_root_add(roots, explore_trash_volume(entry->mnt_dir, EINA_TRUE, EINA_FALSE));
        roots = explore_trash_root_add(roots, explore_trash_volume(entry->mnt_dir, EINA_FALSE, EINA_FALSE));
     }
   endmntent(mounts);
   return roots;
}

static int
explore_trash_put_in(const char *path, const char *root, const char *mount)
{
   char *encoded, *name, *info, *payload;
   const char *basename, *original;
   char date[32];
   struct tm local;
   time_t now;
   size_t length;
   unsigned int suffix;
   FILE *metadata;
   int fd, error;

   if (explore_path_below(path, root) || explore_path_below(root, path) || !strcmp(root, path))
     return EACCES;
   basename = strrchr(path, '/') + 1;
   original = mount && strcmp(mount, "/") ? path + strlen(mount) : path;
   /* The URI encoder takes absolute paths. Volume metadata omits the leading slash. */
   encoded = explore_file_uri_encode(original);
   if (!encoded) return ENOMEM;
   encoded[strlen(encoded) - 2] = '\0';
   now = time(NULL);
   if (!localtime_r(&now, &local) || !strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &local))
     {
        free(encoded);
        return EIO;
     }
   length = strlen(basename);
   if (length > 220) length = 220;
   error = EEXIST;
   for (suffix = 0; suffix < 100000 && error == EEXIST; suffix++)
     {
        name = NULL;
        info = NULL;
        payload = NULL;
        if ((!suffix && asprintf(&name, "%.*s", (int)length, basename) < 0) ||
            (suffix && asprintf(&name, "%.*s.%u", (int)length, basename, suffix) < 0) ||
            asprintf(&info, "%s/info/%s.trashinfo", root, name) < 0 ||
            asprintf(&payload, "%s/files/%s", root, name) < 0)
          error = ENOMEM;
        else
          {
             fd = open(info, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
             if (fd < 0) error = errno;
             else
               {
                  metadata = fdopen(fd, "w");
                  if (!metadata)
                    {
                       error = errno;
                       close(fd);
                    }
                  else
                    {
                       error = fprintf(metadata, "[Trash Info]\nPath=%s\nDeletionDate=%s\n",
                                       encoded + (mount ? 8 : 7), date) < 0 ? EIO : 0;
                       if (fclose(metadata) && !error) error = errno;
                    }
                  if (!error && renameat2(AT_FDCWD, path, AT_FDCWD, payload, RENAME_NOREPLACE))
                    error = errno;
                  if (error) unlink(info);
               }
          }
        free(name);
        free(info);
        free(payload);
     }
   free(encoded);
   return error;
}

int
explore_trash_put(const char *path)
{
   struct stat source, target;
   char *root, *mount;
   const char *name;
   int error;

   name = strrchr(path, '/');
   if (!name || !name[1]) return EINVAL;
   if (lstat(path, &source)) return errno;
   root = explore_trash_home(EINA_TRUE);
   error = EXDEV;
   if (root && !stat(efreet_data_home_get(), &target) && source.st_dev == target.st_dev)
     error = explore_trash_ready(root, EINA_TRUE, EINA_TRUE) ? explore_trash_put_in(path, root, NULL) : EACCES;
   free(root);
   if (error != EXDEV) return error;

   mount = explore_trash_mount(path, source.st_dev);
   if (!mount) return EXDEV;
   root = explore_trash_volume(mount, EINA_TRUE, EINA_TRUE);
   if (!root) root = explore_trash_volume(mount, EINA_FALSE, EINA_TRUE);
   error = root ? explore_trash_put_in(path, root, mount) : EACCES;
   free(root);
   free(mount);
   return error;
}

static char *
explore_trash_metadata(const char *path, char **root)
{
   Eina_List *roots;
   char *candidate, *info;
   const char *name;
   size_t length;

   *root = NULL;
   info = NULL;
   roots = explore_trash_roots();
   EINA_LIST_FREE(roots, candidate)
     {
        length = strlen(candidate);
        if (!info && !strncmp(candidate, path, length) && !strncmp(path + length, "/files/", 7))
          {
             name = path + length + 7;
             if (*name && strcmp(name, ".") && strcmp(name, "..") && !strchr(name, '/') &&
                 asprintf(&info, "%s/info/%s.trashinfo", candidate, name) >= 0)
               {
                  *root = candidate;
                  continue;
               }
          }
        free(candidate);
     }
   return info;
}

static char *
explore_trash_original(const char *root, const char *metadata)
{
   char *line, *original, *uri, *relative, *mount, *marker, *destination;
   size_t capacity, length;
   struct stat info;
   FILE *file;
   int fd, error;
   Eina_Bool header;

   fd = open(metadata, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
   if (fd < 0) return NULL;
   if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_uid != getuid())
     {
        close(fd);
        errno = EINVAL;
        return NULL;
     }
   file = fdopen(fd, "r");
   if (!file)
     {
        error = errno;
        close(fd);
        errno = error;
        return NULL;
     }
   line = NULL;
   capacity = 0;
   original = NULL;
   header = getline(&line, &capacity, file) > 0;
   if (header)
     {
        line[strcspn(line, "\r\n")] = '\0';
        header = !strcmp(line, "[Trash Info]");
     }
   while (header && getline(&line, &capacity, file) > 0)
     {
        if (line[0] == '[') break;
        if (strncmp(line, "Path=", 5)) continue;
        relative = line + 5;
        length = strcspn(relative, "\r\n");
        if (!length || asprintf(&uri, "file://%s%.*s", *relative == '/' ? "" : "/",
                                 (int)length, relative) < 0) break;
        original = explore_file_uri_decode(uri, strlen(uri));
        free(uri);
        if (!original || *relative == '/') break;
        mount = strdup(root);
        marker = mount ? strrchr(mount, '/') : NULL;
        if (marker && !strncmp(marker, "/.Trash-", 8)) *marker = '\0';
        else if (marker)
          {
             *marker = '\0';
             marker = strrchr(mount, '/');
             if (marker && !strcmp(marker, "/.Trash")) *marker = '\0';
             else marker = NULL;
          }
        destination = NULL;
        length = strlen(original);
        if (marker && length > 1 && !strstr(original, "/../") && !strstr(original, "/./") &&
            strcmp(strrchr(original, '/'), "/..") && strcmp(strrchr(original, '/'), "/.") &&
            asprintf(&destination, "%s%s", mount, original) < 0) destination = NULL;
        free(mount);
        free(original);
        original = destination;
        break;
     }
   fclose(file);
   free(line);
   if (!original) errno = EINVAL;
   return original;
}

char *
explore_trash_original_path(const char *root, const char *entry)
{
   char *metadata, *original;

   if (asprintf(&metadata, "%s/info/%s.trashinfo", root, entry) < 0) return NULL;
   original = explore_trash_original(root, metadata);
   free(metadata);
   return original;
}

static int
explore_trash_restore_parent(const char *path)
{
   char *parent;
   const char *slash;
   int error;

   slash = strrchr(path, '/');
   if (!slash || slash == path || strstr(path, "/../") || strstr(path, "/./") ||
       !strcmp(slash, "/..") || !strcmp(slash, "/."))
     return ENOENT;
   parent = strndup(path, slash - path);
   if (!parent) return ENOMEM;
   errno = 0;
   error = ecore_file_mkpath(parent) ? 0 : (errno ? errno : EIO);
   free(parent);
   return error;
}

int
explore_trash_restore_to_origin(const char *path, char **restored_path)
{
   char *root, *metadata, *original;
   int error;
   struct stat info;

   metadata = explore_trash_metadata(path, &root);
   if (!metadata) return EINVAL;
   original = explore_trash_original(root, metadata);
   error = errno;
   if (original)
     {
        error = renameat2(AT_FDCWD, path, AT_FDCWD, original, RENAME_NOREPLACE) ? errno : 0;
        if (error == ENOENT && !lstat(path, &info))
          {
             error = explore_trash_restore_parent(original);
             if (!error && renameat2(AT_FDCWD, path, AT_FDCWD, original, RENAME_NOREPLACE))
               error = errno;
          }
        if (!error)
          {
             unlink(metadata);
             if (restored_path)
               {
                  *restored_path = original;
                  original = NULL;
               }
          }
     }
   free(original);
   free(metadata);
   free(root);
   return error;
}

int
explore_trash_restore(const char *path)
{
   return explore_trash_restore_to_origin(path, NULL);
}

int
explore_trash_remove(const char *path)
{
   char *root, *info;
   int error;

   info = explore_trash_metadata(path, &root);
   if (!info) return EINVAL;
   error = explore_remove_tree(path);
   if (!error && unlink(info) && errno != ENOENT) error = errno;
   free(info);
   free(root);
   return error;
}
