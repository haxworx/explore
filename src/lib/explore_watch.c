#include "explore_watch.h"

#include <stdlib.h>

struct Explore_Watch
{
   Eio_Monitor *monitor;
   Ecore_Timer *timer;
   Ecore_Event_Handler *handlers[11];
   Explore_Watch_Cb changed;
   void *data;
};

static Eina_Bool
explore_watch_notify(void *data)
{
   Explore_Watch *watch;

   watch = data;

   watch->timer = NULL;
   watch->changed(watch->data);
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
explore_watch_event(void *data, int type, void *event)
{
   Explore_Watch *watch;
   Eio_Monitor *monitor;

   watch = data;

   if (type == EIO_MONITOR_ERROR)
     monitor = ((Eio_Monitor_Error *)event)->monitor;
   else
     monitor = ((Eio_Monitor_Event *)event)->monitor;
   if (monitor != watch->monitor) return ECORE_CALLBACK_PASS_ON;
   if (type == EIO_MONITOR_ERROR)
     {
        eio_monitor_del(watch->monitor);
        watch->monitor = NULL;
     }
   if (!watch->timer) watch->timer = ecore_timer_add(0.15, explore_watch_notify, watch);
   return ECORE_CALLBACK_PASS_ON;
}

Eina_Bool
explore_watch_active(const Explore_Watch *watch)
{
   return watch && watch->monitor;
}

void
explore_watch_free(Explore_Watch *watch)
{
   unsigned int i;

   if (!watch) return;
   if (watch->timer) ecore_timer_del(watch->timer);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(watch->handlers); i++)
     if (watch->handlers[i]) ecore_event_handler_del(watch->handlers[i]);
   if (watch->monitor) eio_monitor_del(watch->monitor);
   free(watch);
}

Explore_Watch *
explore_watch_add(const char *path, Explore_Watch_Cb changed, void *data)
{
   unsigned int i;
   const int events[] = {
      EIO_MONITOR_FILE_CREATED, EIO_MONITOR_FILE_DELETED,
      EIO_MONITOR_FILE_MODIFIED, EIO_MONITOR_FILE_CLOSED,
      EIO_MONITOR_DIRECTORY_CREATED, EIO_MONITOR_DIRECTORY_DELETED,
      EIO_MONITOR_DIRECTORY_MODIFIED, EIO_MONITOR_DIRECTORY_CLOSED,
      EIO_MONITOR_SELF_RENAME, EIO_MONITOR_SELF_DELETED, EIO_MONITOR_ERROR
   };
   Explore_Watch *watch;

   watch = calloc(1, sizeof(*watch));

   if (!watch) return NULL;
   watch->monitor = eio_monitor_add(path);
   watch->changed = changed;
   watch->data = data;
   if (!watch->monitor)
     {
        explore_watch_free(watch);
        return NULL;
     }
   for (i = 0; i < EINA_C_ARRAY_LENGTH(events); i++)
     watch->handlers[i] = ecore_event_handler_add(events[i], explore_watch_event, watch);
   return watch;
}
