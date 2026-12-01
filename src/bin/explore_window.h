#ifndef EXPLORE_WINDOW_H
#define EXPLORE_WINDOW_H

#include <Elementary.h>

#include "explore_directory.h"
#include "explore_trash.h"
#include "explore_job.h"
#include "explore_previews.h"
#include "explore_settings.h"
#include "explore_watch.h"

typedef struct Explore_Window Explore_Window;

typedef struct
{
   Explore_Window *window;
   Evas_Object *box, *path_entry, *filter_entry, *items;
   char *path, *drag_uri, *filter;
   Eina_Hash *restore_selection;
   Elm_Object_Item *drag_item;
   Eina_Bool toggle_click, toggle_selected, selection_pending;
   Evas_Object *selection_outline;
   Eina_List *selection_before;
   Ecore_Timer *selection_scroll_timer;
   Eina_Position2D selection_pointer, selection_scroll_origin;
   Eina_Rect selection_cells;
   unsigned int selection_item_count;
   int drag_x, drag_y, drag_anchor_x, drag_anchor_y, icon_gutter;
   Eina_Bool drag_directory, restoring_selection, items_grid;
   Eina_List *files, *history, *history_current, *history_target;
   Ecore_Idler *populate;
   Ecore_Timer *restore_scroll;
   char *restore_anchor_path, *restore_neighbor_path;
   Elm_Object_Item *restore_anchor, *restore_neighbor;
   int restore_anchor_offset;
   Eina_Bool restore_anchor_shown;
   int restore_scroll_x, restore_scroll_y, restore_scroll_content_height;
   double restore_scroll_deadline;
   const Eina_List *next_file;
   unsigned int count, visible, matches;
   Explore_Job *load;
   Explore_Watch *watch;
   Eina_Bool dirty;
} Explore_Pane;

struct Explore_Window
{
   Explore_Window *retired_next;
   Explore_Window *service, *status_window, *close_target, *clipboard_source;
   Eina_List *windows;
   const char *bin_dir;
   Evas_Object *win, *layout, *toolbar, *browser, *workspace, *status;
   Evas_Object *toolbar_separator, *toolbar_spacer, *actions_button, *actions_menu;
   Eina_Bool path_in_toolbar, path_in_display, actions_in_header;
   Eina_Bool dock_visible, dock_hovered;
   Evas_Object *dock_focused;
   Evas_Object *places, *drop_marker, *drop_target;
   Evas_Object *back, *forward, *up, *refresh_button, *split, *context, *controls;
   Evas_Object *search_button, *find_window;
   Evas_Object *view_menu, *theme_chooser;
   Eina_List *details;
   Explore_Job *favorite_job, *settings_job, *transfer_job, *delete_job;
   Evas_Object *delete_dialog, *name_dialog;
   Explore_Job *name_job;
   Evas_Object *transfers_button, *transfers_win, *transfers_rows;
   Evas_Object *about_window;
   Evas_Object *transfers_progress, *transfers_filename, *transfers_metrics;
   Evas_Object *transfer_dialog, *transfer_close_dialog;
   Ecore_Timer *transfer_timer;
   double transfer_show_at;
   Eina_List *transfer_queue, *transfer_history;
   struct Explore_Transfer *transfer_active, *transfer_pending;
   unsigned int property_mutations;
   Eina_Bool exit_after_transfers;
   struct stat context_info;
   char *clipboard_uri, *native_drag_uri;
   Evas_Object *drag_visual, *drag_scroll_target;
   Ecore_Timer *drag_scroll_timer;
   Ecore_Event_Handler *drag_keyboard_handler;
   Eina_Position2D drag_scroll_position;
   Explore_Pane *drag_source;
   unsigned int *drag_pixels;
   int drag_width, drag_height;
   unsigned int clipboard_generation, drag_seat;
   Eina_Bool clipboard_cut, dragging, drag_escape_grabbed;
   Ecore_Job *theme_job;
   Ecore_Event_Handler *theme_config_handler;
   const char *pending_theme;
   Eina_Bool settings_dirty;
   char *context_path;
   Eina_Bool context_directory;
   Explore_Pane panes[2], *active;
   Elm_Genlist_Item_Class *list_class;
   Elm_Gengrid_Item_Class *grid_class;
   Explore_View view;
   char *theme;
   Elm_Theme *widget_theme;
   Explore_Settings settings;
   Explore_Previews *previews;
   Eina_Bool development;
};

Explore_Window *explore_service_window(Explore_Window *window);
const Eina_List *explore_application_windows(const Explore_Window *window);
Eina_List **explore_application_favorites(Explore_Window *window);
void explore_windows_refresh_favorites(Explore_Window *window);
Eina_Bool explore_application_dragging(const Explore_Window *window);
Evas_Object *explore_icon_add(Explore_Window *window, Evas_Object *parent,
                              const char *name);
void explore_open_with_menu_add(Explore_Window *window, Evas_Object *menu, const Explore_File *file);
void explore_context_item(Explore_Window *window, Evas_Object *menu, const char *icon,
                          const char *label, Evas_Smart_Cb action, void *data, Eina_Bool enabled);
Evas_Object *explore_context_at(Explore_Window *window, Evas_Object *anchor, const char *path);
void explore_preferences_changed(Explore_Window *window);
void explore_status_set(Explore_Window *window, const char *message);
void explore_navigation_update(Explore_Window *window);
void explore_pane_history_go(Explore_Pane *pane, Eina_Bool forward);
void explore_item_classes_init(Explore_Window *window);
void explore_pane_init(Explore_Window *window, Explore_Pane *pane);
void explore_pane_filter_show(Explore_Pane *pane);
void explore_pane_filter_toggle(Explore_Pane *pane);
void explore_find_retheme(Explore_Window *window);
void explore_find_show(Explore_Window *window, Eina_Bool contents);
void explore_open_path(Explore_Pane *pane, const char *path, Eina_Bool directory);
void explore_pane_status(Explore_Pane *pane);
void explore_pane_refresh(Explore_Pane *pane);
void explore_pane_select_all(Explore_Pane *pane);
void explore_windows_refresh_parent(Explore_Window *window, const char *path);
void explore_trash_refresh(Explore_Window *window);
void explore_pane_name_dialog(Explore_Pane *pane, const char *path, const struct stat *info);
const char *explore_list_item_style(const Explore_Window *window);
int explore_list_icon_size(const Explore_Window *window, Explore_View view);
void explore_pane_render(Explore_Pane *pane);
void explore_pane_go(Explore_Pane *pane, const char *path);
void explore_pane_clear(Explore_Pane *pane);

#endif
