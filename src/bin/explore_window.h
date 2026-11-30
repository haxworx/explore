#ifndef EXPLORE_WINDOW_H
#define EXPLORE_WINDOW_H

#include <Elementary.h>

#include "explore_directory.h"
#include "explore_job.h"
#include "explore_previews.h"
#include "explore_settings.h"
#include "explore_watch.h"

typedef enum
{
   EXPLORE_SPLIT,
   EXPLORE_LIST,
   EXPLORE_ICONS
} Explore_View;

typedef struct Explore_Window Explore_Window;

typedef struct
{
   Explore_Window *window;
   Evas_Object *box, *path_entry, *items;
   char *path, *drag_uri, *selected_path;
   Elm_Object_Item *drag_item;
   int drag_x, drag_y, drag_anchor_x, drag_anchor_y;
   Eina_Bool drag_directory, restoring_selection, selection_found;
   Eina_List *files, *history, *history_current, *history_target;
   Ecore_Idler *populate;
   const Eina_List *next_file;
   unsigned int count, visible;
   Explore_Job *load;
   Explore_Watch *watch;
   Eina_Bool dirty;
} Explore_Pane;

struct Explore_Window
{
   Evas_Object *win, *layout, *toolbar, *browser, *workspace, *status;
   Evas_Object *places, *drop_marker, *drop_target;
   Evas_Object *back, *forward, *up, *home, *split, *context, *controls;
   Evas_Object *view_menu, *theme_menu, *size_menu, *hidden_button, *refresh;
   Eina_List *details;
   Explore_Job *favorite_job, *settings_job, *transfer_job, *delete_job;
   Evas_Object *delete_dialog;
   struct stat context_info;
   char *clipboard_uri, *native_drag_uri;
   Evas_Object *drag_visual;
   Explore_Pane *drag_source;
   unsigned int *drag_pixels;
   int drag_width, drag_height;
   unsigned int clipboard_generation, transfer_generation, drag_seat;
   Eina_Bool clipboard_cut, dragging;
   Ecore_Job *theme_job;
   const char *pending_theme;
   Eina_Bool settings_dirty;
   char *context_path;
   Eina_Bool context_directory;
   Explore_Pane panes[2], *active;
   Elm_Genlist_Item_Class *list_class;
   Elm_Gengrid_Item_Class *grid_class;
   Explore_View view;
   char *theme;
   Explore_Settings settings;
   Explore_Previews *previews;
   Eina_Bool development;
};

Evas_Object *explore_icon_add(Explore_Window *window, Evas_Object *parent,
                             const char *name);
Evas_Object *explore_context_at(Explore_Window *window, Evas_Object *anchor, const char *path);
void explore_preferences_changed(Explore_Window *window);
void explore_status_set(Explore_Window *window, const char *message);
void explore_navigation_update(Explore_Window *window);
void explore_pane_history_go(Explore_Pane *pane, Eina_Bool forward);
void explore_item_classes_init(Explore_Window *window);
void explore_pane_init(Explore_Window *window, Explore_Pane *pane);
void explore_pane_status(Explore_Pane *pane);
void explore_pane_refresh(Explore_Pane *pane);
void explore_pane_render(Explore_Pane *pane);
void explore_pane_go(Explore_Pane *pane, const char *path);
void explore_pane_clear(Explore_Pane *pane);

#endif
