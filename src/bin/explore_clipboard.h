#ifndef EXPLORE_CLIPBOARD_H
#define EXPLORE_CLIPBOARD_H

#include "explore_window.h"

void explore_clipboard_bind(Explore_Window *window);
void explore_clipboard_copy(Explore_Window *window, const char *path, Eina_Bool cut);
void explore_clipboard_paste(Explore_Window *window, const char *directory);
void explore_clipboard_close(Explore_Window *window);
void explore_drop_target_bind(Explore_Window *window, Evas_Object *obj);
void explore_transfer_pane_bind(Explore_Pane *pane);
void explore_transfer_pane_unbind(Explore_Pane *pane);
const Explore_File *explore_pane_file_at(Explore_Pane *pane, int x, int y);
const Explore_File *explore_pane_file_selected(Explore_Pane *pane);

#endif
