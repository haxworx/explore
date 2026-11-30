#ifndef EXPLORE_CLIPBOARD_H
#define EXPLORE_CLIPBOARD_H

#include "explore_window.h"

void explore_clipboard_bind(Explore_Window *window);
void explore_clipboard_copy(Explore_Pane *pane, const char *path, Eina_Bool cut);
Eina_Bool explore_clipboard_has_selection(Explore_Window *window);
void explore_clipboard_paste(Explore_Window *window, const char *directory);
void explore_clipboard_close(Explore_Window *window);
void explore_clipboard_transfer_finished(Explore_Window *window, const struct Explore_Transfer *transfer);
void explore_drop_target_bind(Explore_Window *window, Evas_Object *obj);
void explore_transfer_pane_bind(Explore_Pane *pane);
void explore_transfer_pane_unbind(Explore_Pane *pane);
const Explore_File *explore_pane_file_at(Explore_Pane *pane, int x, int y);
const Eina_List *explore_pane_selected_items(Explore_Pane *pane, const char *path);

#endif
