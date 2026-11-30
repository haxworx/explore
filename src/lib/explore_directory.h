#ifndef EXPLORE_DIRECTORY_H
#define EXPLORE_DIRECTORY_H

#include <Ecore.h>
#include <sys/stat.h>

typedef struct
{
   char *name;
   char *path, *thumbnail, *trash_origin;
   Eina_Bool thumbnail_ready;
   Eina_Bool directory;
   struct stat info, entry_info;
} Explore_File;

typedef struct
{
   char *requested, *path, *cache;
   Eina_List *files;
   int error;
   unsigned int count, visible;
   Eina_Bool refresh;
} Explore_Directory;

Explore_Directory *explore_directory_new(const char *path, const char *cache, Eina_Bool refresh);
void explore_directory_load(void *data, Ecore_Thread *thread);
void explore_directory_destroy(void *data);
void explore_directory_free(Eina_List *files);

#endif
