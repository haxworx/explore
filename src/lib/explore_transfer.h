#ifndef EXPLORE_TRANSFER_H
#define EXPLORE_TRANSFER_H

#include "explore_job.h"

#include <Ecore.h>
#include <stdatomic.h>
#include <sys/stat.h>

typedef struct
{
   char *path;
   struct stat identity;
   int identity_error;
   Eina_Bool completed;
} Explore_Transfer_Source;

typedef struct Explore_Transfer
{
   Eina_List *sources, *next, *refresh_next;
   char *directory, *prepared_directory, *recovery, *partial_destination;
   Explore_Job *prepare_job;
   int prepare_error;
   Eina_List *move_snapshot;
   size_t move_root_length;
   const char *failed;
   unsigned int completed, skipped, total, references, clipboard_generation, refreshed_items;
   struct stat destination_identity;
   uint64_t byte_total;
   _Atomic unsigned int progress_items;
   _Atomic uint64_t bytes, file_bytes, file_size;
   _Atomic(const char *) current;
   atomic_bool cancel;
   Eina_Bool keep_both, stopped;
   int error;
   Eina_Bool move;
} Explore_Transfer;

char *explore_transfer_recovery_summary(void);
int explore_remove_tree(const char *path);
char *explore_file_uri_encode(const char *path);
char *explore_file_uri_decode(const char *text, size_t length);
Explore_Transfer *explore_transfer_new(const char *uri_list, size_t length,
                                       const char *directory, Eina_Bool move);
Explore_Transfer *explore_transfer_request(const char *uri_list, size_t length,
                                           const char *directory, Eina_Bool move);
void explore_transfer_prepare(void *data, Ecore_Thread *thread);
void explore_transfer_apply_preparation(Explore_Transfer *transfer);
void explore_transfer_run(void *data, Ecore_Thread *thread);
void explore_transfer_free(void *data);

#endif
