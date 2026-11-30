#ifndef EXPLORE_TRANSFERS_H
#define EXPLORE_TRANSFERS_H

#include "explore_window.h"
#include "explore_transfer.h"

Eina_Bool explore_transfers_enqueue(Explore_Window *window, const char *uri, size_t length,
                                    const char *directory, Eina_Bool move, Eina_Bool own);
Eina_Bool explore_transfers_busy(const Explore_Window *window);
Eina_Bool explore_file_mutations_busy(const Explore_Window *window);
void explore_transfers_show_recovery(Explore_Window *window);
void explore_transfers_show(void *data, Evas_Object *obj, void *event);
void explore_transfers_sync(Explore_Window *window);
void explore_transfers_toolbar_update(Explore_Window *window);
void explore_transfers_retheme(Explore_Window *window);
void explore_transfers_request_close(void *data, Evas_Object *obj, void *event);
void explore_transfers_close(Explore_Window *window);

#endif
