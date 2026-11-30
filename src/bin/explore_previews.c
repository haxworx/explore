#define _GNU_SOURCE
#include "explore_previews.h"

#include <Efreet.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "explore_process.h"

#define EXPLORE_PREVIEW_STATE_LIMIT 4096

typedef struct
{
   const char *source, *target;
} Explore_Preview;

typedef enum
{
   EXPLORE_PREVIEW_READY = 1,
   EXPLORE_PREVIEW_FAILED
} Explore_Preview_State;

struct Explore_Previews
{
   char *directory;
   char *helper;
   Eina_Hash *states, *waiting;
   Eina_List *pending;
   Explore_Preview *current;
   Ecore_Exe *process;
   Ecore_Event_Handler *handler;
   Ecore_Timer *timeout;
   Explore_Previews_Cb changed;
   void *data;
};

static void
explore_preview_free(Explore_Preview *preview)
{
   if (!preview) return;
   eina_stringshare_del(preview->source);
   eina_stringshare_del(preview->target);
   free(preview);
}

static void
explore_preview_complete(Explore_Previews *previews, Explore_Preview *preview,
                         Explore_Preview_State state)
{
   eina_hash_del_by_key(previews->waiting, preview->target);
   if (eina_hash_population(previews->states) >= EXPLORE_PREVIEW_STATE_LIMIT)
     eina_hash_free_buckets(previews->states);
   eina_hash_add(previews->states, preview->target, (void *)state);
   explore_preview_free(preview);
}

static Eina_Bool
explore_previews_timeout(void *data)
{
   Explore_Previews *previews;

   previews = data;

   previews->timeout = NULL;
   ecore_exe_terminate(previews->process);
   return ECORE_CALLBACK_CANCEL;
}

static void
explore_previews_advance(Explore_Previews *previews)
{
   while (!previews->process && previews->pending)
     {
        Explore_Preview *preview;

        preview = eina_list_data_get(previews->pending);
        const char *args[] = { previews->helper, preview->source, preview->target, NULL };

        previews->pending = eina_list_remove_list(previews->pending, previews->pending);
        previews->process = explore_process_run(args, ECORE_EXE_TERM_WITH_PARENT);
        if (previews->process)
          {
             previews->current = preview;
             previews->timeout = ecore_timer_add(10.0, explore_previews_timeout, previews);
          }
        else explore_preview_complete(previews, preview, EXPLORE_PREVIEW_FAILED);
     }
}

static Eina_Bool
explore_previews_exited(void *data, int type EINA_UNUSED, void *event)
{
   Explore_Previews *previews;
   Ecore_Exe_Event_Del *result;
   Eina_Bool ready;

   previews = data;
   result = event;

   if (!previews->process || result->exe != previews->process) return ECORE_CALLBACK_PASS_ON;
   if (previews->timeout)
     {
        ecore_timer_del(previews->timeout);
        previews->timeout = NULL;
     }
   ready = result->exited && !result->exit_code;
   explore_preview_complete(previews, previews->current,
                            ready ? EXPLORE_PREVIEW_READY : EXPLORE_PREVIEW_FAILED);
   previews->current = NULL;
   previews->process = NULL;
   explore_previews_advance(previews);
   previews->changed(previews->data);
   return ECORE_CALLBACK_PASS_ON;
}

Explore_Previews *
explore_previews_new(const char *bin_dir, Explore_Previews_Cb changed, void *data)
{
   const char *cache;
   Explore_Previews *previews;

   cache = efreet_cache_home_get();

   if (!cache) return NULL;
   previews = calloc(1, sizeof(*previews));
   if (!previews) return NULL;
   previews->states = eina_hash_string_superfast_new(NULL);
   previews->waiting = eina_hash_string_superfast_new(NULL);
   if (asprintf(&previews->directory, "%s/explore/thumbnails/v2", cache) < 0)
     previews->directory = NULL;
   if (asprintf(&previews->helper, "%s/explore_thumb", bin_dir) < 0) previews->helper = NULL;
   previews->changed = changed;
   previews->data = data;
   previews->handler = ecore_event_handler_add(ECORE_EXE_EVENT_DEL,
                                               explore_previews_exited, previews);
   if (!previews->states || !previews->waiting || !previews->directory ||
       !previews->helper || !previews->handler)
     {
        explore_previews_free(previews);
        return NULL;
     }
   return previews;
}

const char *
explore_previews_path(const Explore_Previews *previews)
{
   return previews ? previews->directory : NULL;
}

const char *
explore_previews_request(Explore_Previews *previews, const Explore_File *file)
{
   Explore_Preview *preview;
   void *state;

   if (!previews || !file->thumbnail) return NULL;
   if (file->thumbnail_ready) return file->thumbnail;
   state = eina_hash_find(previews->states, file->thumbnail);
   if (state == (void *)EXPLORE_PREVIEW_READY) return file->thumbnail;
   if (state || eina_list_count(previews->pending) >= 48 ||
       eina_hash_find(previews->waiting, file->thumbnail)) return NULL;
   preview = calloc(1, sizeof(*preview));
   if (!preview) return NULL;
   preview->source = eina_stringshare_add(file->path);
   preview->target = eina_stringshare_add(file->thumbnail);
   if (!preview->source || !preview->target ||
       !eina_hash_add(previews->waiting, preview->target, preview))
     {
        explore_preview_free(preview);
        return NULL;
     }
   previews->pending = eina_list_append(previews->pending, preview);
   if (eina_list_last_data_get(previews->pending) != preview)
     {
        eina_hash_del_by_key(previews->waiting, preview->target);
        explore_preview_free(preview);
        return NULL;
     }
   explore_previews_advance(previews);
   return NULL;
}

void
explore_previews_reset(Explore_Previews *previews)
{
   Explore_Preview *preview;

   if (!previews) return;
   EINA_LIST_FREE(previews->pending, preview)
     {
        eina_hash_del_by_key(previews->waiting, preview->target);
        explore_preview_free(preview);
     }
}

void
explore_previews_free(Explore_Previews *previews)
{
   if (!previews) return;
   if (previews->handler) ecore_event_handler_del(previews->handler);
   if (previews->timeout) ecore_timer_del(previews->timeout);
   if (previews->process)
     {
        ecore_exe_terminate(previews->process);
        ecore_exe_free(previews->process);
     }
   explore_preview_free(previews->current);
   explore_previews_reset(previews);
   if (previews->waiting) eina_hash_free(previews->waiting);
   if (previews->states) eina_hash_free(previews->states);
   free(previews->helper);
   free(previews->directory);
   free(previews);
}
