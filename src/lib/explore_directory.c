#define _GNU_SOURCE
#include "explore_directory.h"
#include "explore_thumbnail.h"
#include "explore_trash.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int
explore_file_compare(const void *left, const void *right)
{
   const Explore_File *a, *b;
   int order;

   a = left;
   b = right;

   if (a->directory != b->directory) return a->directory ? -1 : 1;
   order = strcasecmp(a->name, b->name);
   return order ? order : strcmp(a->name, b->name);
}

static void
explore_file_free(Explore_File *file)
{
   free(file->name);
   free(file->path);
   free(file->thumbnail);
   free(file->trash_origin);
   free(file);
}

void
explore_directory_free(Eina_List *files)
{
   Explore_File *file;

   EINA_LIST_FREE(files, file)
     explore_file_free(file);
}

static Eina_Bool
explore_directory_read(Explore_Directory *result, const char *path, const char *trash_root,
                       Ecore_Thread *thread)
{
   const char *cache;
   DIR *directory;
   Eina_List *items;
   struct dirent *entry;
   int error;

   cache = result->cache;
   directory = opendir(path);
   items = result->files;
   result->files = NULL;

   if (!directory)
     {
        result->files = items;
        return EINA_FALSE;
     }
   for (;;)
     {
        Explore_File *file;
        if (ecore_thread_check(thread))
          {
             error = ECANCELED;
             break;
          }

        errno = 0;
        entry = readdir(directory);
        error = errno;
        if (!entry) break;
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;

        file = calloc(1, sizeof(*file));
        if (!file)
          {
             error = ENOMEM;
             break;
          }
        if (trash_root)
          {
             const char *basename;

             file->trash_origin = explore_trash_original_path(trash_root, entry->d_name);
             basename = file->trash_origin ? strrchr(file->trash_origin, '/') : NULL;
             if (basename && basename[1]) file->name = strdup(basename + 1);
          }
        if (!file->name) file->name = strdup(entry->d_name);
        if (!file->name || asprintf(&file->path, "%s%s%s", path,
                                    !strcmp(path, "/") ? "" : "/", entry->d_name) < 0)
          {
             explore_file_free(file);
             error = ENOMEM;
             break;
          }
        if (!lstat(file->path, &file->entry_info))
          {
             file->info = file->entry_info;
             if (S_ISLNK(file->entry_info.st_mode))
               {
                  struct stat target;

                  if (!stat(file->path, &target)) file->info = target;
               }
             file->directory = S_ISDIR(file->info.st_mode);
          }
        if (cache && explore_thumbnail_supported(file->path, &file->info))
          {
             file->thumbnail = explore_thumbnail_key(cache, file->path, &file->info);
             file->thumbnail_ready = file->thumbnail && !access(file->thumbnail, R_OK);
          }
        items = eina_list_prepend(items, file);
        if (eina_list_data_get(items) != file)
          {
             explore_file_free(file);
             error = ENOMEM;
             break;
          }
        result->count++;
        if (file->name[0] != '.' || !strcmp(result->path, EXPLORE_TRASH_PATH)) result->visible++;
     }

   closedir(directory);
   if (error)
     {
        explore_directory_free(items);
        errno = error;
        return EINA_FALSE;
     }
   result->files = items;
   return EINA_TRUE;
}

Explore_Directory *
explore_directory_new(const char *path, const char *cache, Eina_Bool refresh)
{
   Explore_Directory *directory;

   directory = calloc(1, sizeof(*directory));

   if (!directory) return NULL;
   directory->requested = strdup(path);
   directory->cache = cache ? strdup(cache) : NULL;
   if (!directory->requested || (cache && !directory->cache))
     {
        explore_directory_destroy(directory);
        return NULL;
     }
   directory->refresh = refresh;
   return directory;
}

void
explore_directory_load(void *data, Ecore_Thread *thread)
{
   Explore_Directory *directory;
   Eina_List *roots;
   char *root, *files;

   directory = data;

   if (!strcmp(directory->requested, EXPLORE_TRASH_PATH))
     {
        directory->path = strdup(EXPLORE_TRASH_PATH);
        if (!directory->path)
          {
             directory->error = ENOMEM;
             return;
          }
        roots = explore_trash_roots();
        EINA_LIST_FREE(roots, root)
          {
             if (!directory->error && asprintf(&files, "%s/files", root) >= 0)
               {
                  if (!explore_directory_read(directory, files, root, thread) && errno != ENOENT)
                    directory->error = errno;
                  free(files);
               }
             free(root);
          }
     }
   else
     {
        directory->path = realpath(directory->requested, NULL);
        if (!directory->path || !explore_directory_read(directory, directory->path, NULL, thread))
          directory->error = errno;
     }
   directory->files = eina_list_sort(directory->files, 0, explore_file_compare);
}

void
explore_directory_destroy(void *data)
{
   Explore_Directory *directory;

   directory = data;

   explore_directory_free(directory->files);
   free(directory->cache);
   free(directory->requested);
   free(directory->path);
   free(directory);
}
