#define _GNU_SOURCE
#include "explore_directory.h"
#include "explore_thumbnail.h"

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
   const Explore_File *a = left, *b = right;
   int order;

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
explore_directory_read(Explore_Directory *result, Ecore_Thread *thread)
{
   const char *path = result->path, *cache = result->cache;
   DIR *directory = opendir(path);
   Eina_List *items = NULL;
   struct dirent *entry;
   int error;

   if (!directory) return EINA_FALSE;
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
        file->name = strdup(entry->d_name);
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
        if (file->name[0] != '.') result->visible++;
     }

   closedir(directory);
   if (error)
     {
        explore_directory_free(items);
        errno = error;
        return EINA_FALSE;
     }
   result->files = eina_list_sort(items, 0, explore_file_compare);
   return EINA_TRUE;
}

Explore_Directory *
explore_directory_new(const char *path, const char *cache, Eina_Bool refresh)
{
   Explore_Directory *directory = calloc(1, sizeof(*directory));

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
   Explore_Directory *directory = data;

   directory->path = realpath(directory->requested, NULL);
   if (!directory->path ||
       !explore_directory_read(directory, thread))
     directory->error = errno;
}

void
explore_directory_destroy(void *data)
{
   Explore_Directory *directory = data;

   explore_directory_free(directory->files);
   free(directory->cache);
   free(directory->requested);
   free(directory->path);
   free(directory);
}
