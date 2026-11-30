#define _GNU_SOURCE
#include "explore_file_ops.h"
#include "explore_trash.h"
#include "explore_thumbnail.h"
#include "explore_transfer.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

Explore_File_Operation *
explore_file_operation_new(const char *path)
{
   Explore_File_Operation *op;

   op = calloc(1, sizeof(*op));

   if (!op) return NULL;
   op->path = strdup(path);
   if (!op->path)
     {
        free(op);
        return NULL;
     }
   return op;
}

void
explore_file_operation_free(void *data)
{
   Explore_File_Operation *op;

   op = data;

   if (op->mutation_counter) (*op->mutation_counter)--;
   free(op->path);
   free(op->name);
   free(op->destination);
   free(op->owner);
   free(op->group);
   free(op->link);
   free(op->cache);
   free(op->thumbnail);
   free(op);
}

static int
explore_file_rename(Explore_File_Operation *op)
{
   const char *slash;

   slash = strrchr(op->path, '/');

   if (!slash || !op->name || !*op->name || strchr(op->name, '/') ||
       !strcmp(op->name, ".") || !strcmp(op->name, ".."))
     return EINVAL;
   if (!strcmp(slash + 1, op->name)) return 0;
   if (asprintf(&op->destination, "%.*s/%s", (int)(slash - op->path),
                op->path, op->name) < 0)
     {
        op->destination = NULL;
        return ENOMEM;
     }
#ifdef __linux__
   if (renameat2(AT_FDCWD, op->path, AT_FDCWD, op->destination, RENAME_NOREPLACE))
     return errno;
   return 0;
#else
   return ENOTSUP;
#endif
}

static int
explore_file_inspect(Explore_File_Operation *op)
{
   char buffer[16384];
   struct passwd user, *pw;
   struct group group, *gr;

   if (lstat(op->path, &op->info)) return errno;
   if (!getpwuid_r(op->info.st_uid, &user, buffer, sizeof(buffer), &pw) && pw)
     op->owner = strdup(pw->pw_name);
   if (!getgrgid_r(op->info.st_gid, &group, buffer, sizeof(buffer), &gr) && gr)
     op->group = strdup(gr->gr_name);
   if (S_ISLNK(op->info.st_mode))
     {
        ssize_t length;

        length = readlink(op->path, buffer, sizeof(buffer) - 1);

        if (length >= 0 && (size_t)length < sizeof(buffer) - 1)
          op->link = strndup(buffer, length);
     }
   if (op->cache && explore_thumbnail_supported(op->path, &op->info))
     {
        op->thumbnail = explore_thumbnail_key(op->cache, op->path, &op->info);
        op->thumbnail_ready = op->thumbnail && !access(op->thumbnail, R_OK);
     }
   return 0;
}

static int
explore_file_permissions(Explore_File_Operation *op)
{
#ifdef __linux__
   struct stat current;
   char descriptor[64];
   int fd, error;

   error = 0;

   fd = open(op->path, O_PATH | O_NOFOLLOW | O_CLOEXEC);
   if (fd < 0) return errno;
   if (fstat(fd, &current))
     error = errno;
   else if (current.st_dev != op->info.st_dev || current.st_ino != op->info.st_ino)
     error = ESTALE;
   else if (S_ISLNK(current.st_mode))
     error = ENOTSUP;
   else
     {
        snprintf(descriptor, sizeof(descriptor), "/proc/self/fd/%d", fd);
        if (chmod(descriptor, op->mode)) error = errno;
     }
   close(fd);
   return error;
#else
   if (fchmodat(AT_FDCWD, op->path, op->mode, AT_SYMLINK_NOFOLLOW)) return errno;
   return 0;
#endif
}

void
explore_file_operation_run(void *data, Ecore_Thread *thread)
{
   Explore_File_Operation *op;
   struct stat current;

   op = data;

   if (op->action == EXPLORE_FILE_INSPECT_TARGET)
     {
        op->destination = realpath(op->path, NULL);
        if (!op->destination || stat(op->destination, &op->info)) op->error = errno;
        return;
     }

   if (op->action == EXPLORE_FILE_INSPECT)
     {
        op->error = explore_file_inspect(op);
        return;
     }

   if (op->action == EXPLORE_FILE_MKDIR)
     {
        op->error = mkdir(op->path, 0777) ? errno : 0;
        return;
     }
   if (lstat(op->path, &current))
     op->error = errno;
   else if (current.st_dev != op->info.st_dev || current.st_ino != op->info.st_ino)
     op->error = ESTALE;
   else if (op->action == EXPLORE_FILE_DELETE)
     op->error = ecore_thread_check(thread) ? ECANCELED : explore_remove_tree(op->path);
   else if (op->action == EXPLORE_FILE_TRASH)
     op->error = explore_trash_put(op->path);
   else if (op->action == EXPLORE_FILE_RESTORE)
     op->error = explore_trash_restore_to_origin(op->path, &op->destination);
   else if (op->action == EXPLORE_FILE_TRASH_DELETE)
     op->error = explore_trash_remove(op->path);
   else if (op->action == EXPLORE_FILE_RENAME)
     op->error = explore_file_rename(op);
   else
     op->error = explore_file_permissions(op);
}
