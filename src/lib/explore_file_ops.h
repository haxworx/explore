#ifndef EXPLORE_FILE_OPS_H
#define EXPLORE_FILE_OPS_H

#include <Ecore.h>
#include <sys/stat.h>

typedef enum
{
   EXPLORE_FILE_INSPECT,
   EXPLORE_FILE_INSPECT_TARGET,
   EXPLORE_FILE_RENAME,
   EXPLORE_FILE_DELETE,
   EXPLORE_FILE_TRASH,
   EXPLORE_FILE_RESTORE,
   EXPLORE_FILE_TRASH_DELETE,
   EXPLORE_FILE_MKDIR,
   EXPLORE_FILE_PERMISSIONS
} Explore_File_Action;

typedef struct
{
   Explore_File_Action action;
   char *path, *name, *destination, *owner, *group, *link;
   char *cache, *thumbnail;
   Eina_Bool thumbnail_ready;
   struct stat info;
   mode_t mode;
   int error;
   unsigned int *mutation_counter;
} Explore_File_Operation;

Explore_File_Operation *explore_file_operation_new(const char *path);
void explore_file_operation_run(void *data, Ecore_Thread *thread);
void explore_file_operation_free(void *data);

#endif
