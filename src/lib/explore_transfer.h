#ifndef EXPLORE_TRANSFER_H
#define EXPLORE_TRANSFER_H

#include <Ecore.h>

typedef struct
{
   Eina_List *sources;
   char *directory, *recovery;
   const char *failed;
   unsigned int completed;
   int error;
   Eina_Bool move;
} Explore_Transfer;

int explore_remove_tree(const char *path);
char *explore_file_uri_encode(const char *path);
Explore_Transfer *explore_transfer_new(const char *uri_list, size_t length,
                                       const char *directory, Eina_Bool move);
void explore_transfer_run(void *data, Ecore_Thread *thread);
void explore_transfer_free(void *data);

#endif
