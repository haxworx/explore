#define _GNU_SOURCE
#include "explore_window.h"

#include <Efreet_Mime.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "explore_process.h"
#include "explore_properties.h"
#include "explore_places.h"
#include "explore_clipboard.h"
#include "explore_transfers.h"
#include "explore_delete.h"
#include "explore_i18n.h"

#define EXPLORE_PANE_HISTORY_LIMIT 256

static void explore_pane_focus(void *data, Evas_Object *obj, void *event_info);
static void explore_pane_type_to_search(void *data, Evas *canvas, Evas_Object *obj, void *event);

const char *
explore_list_item_style(const Explore_Window *window)
{
   return window->settings.theme ? "explore" : "default";
}

int
explore_list_icon_size(const Explore_Window *window, Explore_View view)
{
   static const int sizes[] = { 20, 30, 48 };

   return ELM_SCALE_SIZE(sizes[window->settings.icon_size[view]]);
}

static char *
explore_item_text(void *data, Evas_Object *obj, const char *part)
{
   const Explore_File *file;
   const Explore_Pane *pane;

   if (strcmp(part, "elm.text")) return NULL;
   file = data;
   pane = evas_object_data_get(obj, "explore_pane");
   if (pane && pane->items_grid) return strdup(file->name);
   return elm_entry_utf8_to_markup(file->name);
}

static Evas_Object *
explore_item_mime_icon(Evas_Object *parent, const Explore_File *file)
{
   const char *mime, *theme, *group;
   Evas_Object *icon;

   mime = file->directory ? "inode/directory" :
          elm_need_efreet() ? efreet_mime_type_get(file->path) : NULL;
   if (!mime) return NULL;

   group = eina_slstr_printf("e/icons/fileman/mime/%s", mime);
   theme = elm_theme_group_path_find(elm_theme_default_get(), group);
   if (!theme) return NULL;

   icon = elm_icon_add(parent);
   if (icon && elm_image_file_set(icon, theme, group)) return icon;
   if (icon) evas_object_del(icon);
   return NULL;
}

static Evas_Object *
explore_item_icon(void *data, Evas_Object *obj, const char *part)
{
   const Explore_File *file;
   Explore_Pane *pane;

   file = data;
   pane = evas_object_data_get(obj, "explore_pane");

   if (strcmp(part, "elm.swallow.icon")) return NULL;
   const char *thumbnail;
   Evas_Object *image;

   thumbnail = explore_previews_request(pane->window->previews, file);
   image = NULL;

   if (thumbnail)
     {
        image = elm_image_add(obj);
        if (!elm_image_file_set(image, thumbnail, NULL))
          {
             evas_object_del(image);
             image = NULL;
          }
     }
   if (!image && !pane->window->widget_theme)
     image = explore_item_mime_icon(obj, file);
   if (!image)
     {
        const char *icon = file->directory ? "folder" : "file";

        if (file->thumbnail && (!pane->window->widget_theme ||
                                elm_layout_data_get(pane->window->layout, "retro_artwork") ||
                                elm_layout_data_get(pane->window->layout, "photo_icon")))
          icon = "photo";
        image = explore_icon_add(pane->window, obj, icon);
     }
   if (pane->window->view != EXPLORE_ICONS)
     {
        int size = explore_list_icon_size(pane->window, pane->window->view);

        evas_object_size_hint_min_set(image, size, size);
        evas_object_size_hint_max_set(image, size, size);
     }
   return image;
}

static void
explore_pane_readout_set(Evas_Object *layout, const char *part, const char *value)
{
   Evas_Object *edje = elm_layout_edje_get(layout);
   const char *old = edje_object_part_text_get(edje, part);

   if (old && !strcmp(old, value)) return;
   edje_object_part_text_set(edje, part, value);
   elm_layout_signal_emit(layout, "explore,readout,changed", part);
}

static void
explore_pane_readouts_update(Explore_Window *window, const Explore_File *file)
{
   Explore_Pane *active = window->active;
   Eina_Bool split = window->view == EXPLORE_SPLIT;
   const char *left = split ? window->panes[0].path : NULL;
   const char *right = split ? window->panes[1].path : NULL;

   if (!edje_object_part_exists(elm_layout_edje_get(window->layout), "console.readout.file"))
     return;
   if (!file && active && active->items)
     {
        Elm_Object_Item *item = active->items_grid ? elm_gengrid_selected_item_get(active->items) :
                                                     elm_genlist_selected_item_get(active->items);

        if (!item) item = elm_object_focused_item_get(active->items);
        if (item) file = elm_object_item_data_get(item);
     }
   if (left && !strcmp(left, EXPLORE_TRASH_PATH)) left = _("Trash");
   if (right && !strcmp(right, EXPLORE_TRASH_PATH)) right = _("Trash");
   explore_pane_readout_set(window->layout, "console.readout.file", file ? file->name : "MASTER MIX");
   explore_pane_readout_set(window->layout, "console.readout.left", left ? left : "DECK A");
   explore_pane_readout_set(window->layout, "console.readout.right", right ? right : "DECK B");
}

void
explore_pane_status(Explore_Pane *pane)
{
   char message[64];
   unsigned int count;

   count = pane->filter ? pane->matches :
           pane->window->settings.hidden ? pane->count : pane->visible;

   snprintf(message, sizeof(message), P_("%u item", "%u items", count), count);
   explore_status_set(pane->window, message);
}

static void
explore_pane_selected(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Pane *pane;
   const Explore_File *file;

   pane = data;
   if (!pane->window->win || pane->restoring_selection) return;
   file = elm_object_item_data_get(event_info);

   if (!file) return;
   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_status_set(pane->window, file->trash_origin ? file->trash_origin : file->name);
   explore_pane_readouts_update(pane->window, file);
}

static void
explore_pane_readout_focused(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Pane *pane = data;

   if (pane->window->win && pane == pane->window->active && !pane->restoring_selection)
     explore_pane_readouts_update(pane->window, elm_object_item_data_get(event_info));
}

static void
explore_pane_readout_unselected(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Pane *pane = data;

   if (pane->window->win && pane == pane->window->active && !pane->restoring_selection)
     explore_pane_readouts_update(pane->window, NULL);
}

void
explore_open_path(Explore_Pane *pane, const char *path, Eina_Bool directory)
{
   const char *args[] = { "xdg-open", path, NULL };

   pane->window->active = pane;
   if (directory)
     {
        explore_pane_go(pane, path);
        return;
     }

   if (!explore_process_run(args, 0))
     explore_status_set(pane->window, _("Could not start xdg-open"));
}

static void
explore_pane_open(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   const Explore_File *file;
   Explore_Pane *pane;

   pane = data;
   file = elm_object_item_data_get(event_info);
   if (file && pane->path && strcmp(pane->path, EXPLORE_TRASH_PATH))
     explore_open_path(pane, file->path, file->directory);
}

static void
explore_context_open(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;

   explore_open_path(pane, pane->window->context_path, pane->window->context_directory);
}

static void
explore_context_properties(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;

   explore_properties_show(window, window->context_path);
}

Evas_Object *
explore_context_at(Explore_Window *window, Evas_Object *anchor, const char *path)
{
   char *copy;
   int x, y;

   copy = strdup(path);

   if (!copy) return NULL;
   if (window->context) evas_object_del(window->context);
   free(window->context_path);
   window->context_path = copy;
   window->context_directory = EINA_FALSE;
   window->context = elm_menu_add(window->win);
   if (!window->context) return NULL;
   if (window->widget_theme) elm_object_style_set(window->context, "explore/context");
   elm_menu_parent_set(window->context, window->layout);
   evas_pointer_canvas_xy_get(evas_object_evas_get(anchor), &x, &y);
   elm_menu_move(window->context, x, y);
   return window->context;
}

static void
explore_context_cut(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;
   explore_clipboard_copy(pane, pane->window->context_path, EINA_TRUE);
}

static void
explore_context_copy(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;
   explore_clipboard_copy(pane, pane->window->context_path, EINA_FALSE);
}

static void
explore_context_paste(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;

   explore_clipboard_paste(pane->window, pane->window->context_directory ?
                          pane->window->context_path : pane->path);
}

static void
explore_context_delete(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;
   Explore_Window *window;

   pane = data;
   window = pane->window;
   explore_delete_confirm(pane, window->context_path, &window->context_info, EXPLORE_FILE_TRASH_DELETE);
}

static void
explore_context_trash(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;
   Explore_Window *window;
   Explore_File_Action action;

   pane = data;
   window = pane->window;
   action = !strcmp(pane->path, EXPLORE_TRASH_PATH) ? EXPLORE_FILE_RESTORE : EXPLORE_FILE_TRASH;
   explore_delete_confirm(pane, window->context_path, &window->context_info, action);
}

static void
explore_context_rename(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;
   explore_pane_name_dialog(pane, pane->window->context_path, &pane->window->context_info);
}

static void
explore_context_new_folder(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_pane_name_dialog(data, NULL, NULL);
}

static Eina_Bool
explore_context_parent_writable(const char *path)
{
   const char *slash;
   char *parent;
   Eina_Bool writable;

   slash = strrchr(path, '/');
   if (!slash || !slash[1]) return EINA_FALSE;
   parent = slash == path ? strdup("/") : strndup(path, slash - path);
   if (!parent) return EINA_FALSE;
   writable = !access(parent, W_OK | X_OK);
   free(parent);
   return writable;
}

static Eina_Bool
explore_context_selection_writable(const Eina_List *selected, const Explore_File *file)
{
   const Eina_List *node;
   Elm_Object_Item *item;

   if (!selected) return explore_context_parent_writable(file->path);
   EINA_LIST_FOREACH(selected, node, item)
     {
        file = elm_object_item_data_get(item);
        if (!explore_context_parent_writable(file->path)) return EINA_FALSE;
     }
   return EINA_TRUE;
}

static Eina_Bool
explore_context_has_restore_source(const Eina_List *selected, const Explore_File *file)
{
   const Eina_List *node;
   Elm_Object_Item *item;

   if (!selected) return !!file->trash_origin;
   EINA_LIST_FOREACH(selected, node, item)
     {
        file = elm_object_item_data_get(item);
        if (file->trash_origin) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static Eina_Bool
explore_context_can_paste(Explore_Window *window, const char *directory)
{
   return !explore_service_window(window)->exit_after_transfers &&
          !access(directory, W_OK | X_OK) && explore_clipboard_has_selection(window);
}

static void
explore_context_show(void *data, Evas_Object *obj, void *event_info)
{
   Explore_Pane *pane;
   Explore_Window *window;
   const Explore_File *file;
   const Eina_List *selected;
   Evas_Object *menu;
   Eina_Bool single, writable, can_remove, favorite;
   int x, y;

   pane = data;
   window = pane->window;
   file = elm_object_item_data_get(event_info);
   if (pane->items_grid)
     {
        evas_pointer_canvas_xy_get(evas_object_evas_get(obj), &x, &y);
        if (explore_pane_file_at(pane, x, y) != file) return;
     }
   if (!file || !(menu = explore_context_at(window, obj, file->path))) return;
   window->context_directory = file->directory;
   window->context_info = file->entry_info;
   window->active = pane;
   explore_navigation_update(window);
   selected = explore_pane_selected_items(pane, file->path);
   single = eina_list_count(selected) <= 1;
   writable = explore_context_selection_writable(selected, file);
   writable = writable && !explore_transfers_busy(window) && !explore_file_mutations_busy(window);
   can_remove = writable && !window->delete_dialog;
   if (!strcmp(pane->path, EXPLORE_TRASH_PATH))
     {
        explore_context_item(window, menu, "untrash", _("Restore"), explore_context_trash, pane,
                             can_remove && explore_context_has_restore_source(selected, file));
        elm_menu_item_separator_add(menu, NULL);
        explore_context_item(window, menu, "delete", _("Delete Permanently…"), explore_context_delete, pane, can_remove);
        evas_object_show(menu);
        return;
     }

   explore_context_item(window, menu, "open", _("Open"), explore_context_open, pane, single);
   if (single && S_ISREG(file->info.st_mode))
     explore_open_with_menu_add(window, menu, file);
   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, "cut", _("Cut"), explore_context_cut, pane,
                        explore_context_selection_writable(selected, file));
   explore_context_item(window, menu, "copy", _("Copy"), explore_context_copy, pane, EINA_TRUE);
   explore_context_item(window, menu, "paste", file->directory && single ? _("Paste Into Folder") : _("Paste"),
                        explore_context_paste, pane,
                        single && explore_context_can_paste(window, file->directory ? file->path : pane->path));
   explore_context_item(window, menu, "rename", _("Rename…"), explore_context_rename, pane,
                        single && writable && !window->name_dialog && !window->name_job);

   elm_menu_item_separator_add(menu, NULL);
   favorite = single && file->directory && explore_favorite_contains(window, file->path);
   explore_context_item(window, menu, favorite ? "unfavorite" : "favorite", favorite ? _("Remove from Favorites") : _("Add to Favorites"),
                        favorite ? explore_favorite_remove : explore_favorite_select, window,
                        favorite || (single && file->directory && !window->favorite_job &&
                                     eina_list_count(*explore_application_favorites(window)) < EXPLORE_FAVORITE_LIMIT));

   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, "trash", _("Move to Trash"), explore_context_trash, pane, can_remove);
   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, "properties", _("Properties"), explore_context_properties, window, single);
   evas_object_show(menu);
}

static void
explore_context_empty(void *data, Evas *canvas EINA_UNUSED, Evas_Object *obj, void *event)
{
   Explore_Pane *pane;
   Explore_Window *window;
   Evas_Event_Mouse_Up *mouse;
   Evas_Object *menu;

   pane = data;
   window = pane->window;
   mouse = event;

   if (mouse->button != 3 || !pane->path || !strcmp(pane->path, EXPLORE_TRASH_PATH) ||
       explore_pane_file_at(pane, mouse->canvas.x, mouse->canvas.y)) return;
   menu = explore_context_at(window, obj, pane->path);
   if (!menu) return;
   window->active = pane;
   explore_navigation_update(window);
   explore_context_item(window, menu, "new_folder", _("New Folder…"), explore_context_new_folder, pane,
                        !window->name_dialog && !explore_transfers_busy(window) &&
                        !explore_file_mutations_busy(window) && !access(pane->path, W_OK | X_OK));
   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, "paste", _("Paste"), explore_context_paste, pane,
                        explore_context_can_paste(window, pane->path));
   evas_object_show(menu);
}

static void
explore_pane_anchor_clear(Explore_Pane *pane)
{
   free(pane->restore_anchor_path);
   free(pane->restore_neighbor_path);
   pane->restore_anchor_path = NULL;
   pane->restore_neighbor_path = NULL;
   pane->restore_anchor = NULL;
   pane->restore_neighbor = NULL;
   pane->restore_anchor_shown = EINA_FALSE;
}

static void
explore_pane_anchor_capture(Explore_Pane *pane)
{
   Elm_Object_Item *item;
   Evas_Object *track;
   const Explore_File *file;
   int x, y, width, row_y;

   if (!pane->restore_scroll_y || pane->items_grid) return;
   evas_object_geometry_get(pane->items, &x, &y, &width, NULL);
   item = elm_genlist_at_xy_item_get(pane->items, x + width / 2, y + 1, NULL);
   if (!item) return;
   track = elm_object_item_track(item);
   if (!track) return;
   evas_object_geometry_get(track, NULL, &row_y, NULL, NULL);
   elm_object_item_untrack(item);
   file = elm_object_item_data_get(item);
   pane->restore_anchor_path = strdup(file->path);
   pane->restore_anchor_offset = row_y - y;
   item = elm_genlist_item_next_get(item);
   if (item)
     {
        file = elm_object_item_data_get(item);
        pane->restore_neighbor_path = strdup(file->path);
     }
}

static Eina_Bool
explore_pane_restore_scroll(void *data)
{
   Explore_Pane *pane;
   int width, height, content_height, scroll_y, view_y, row_y;
   Elm_Object_Item *item;
   Evas_Object *track;

   pane = data;
   elm_scroller_region_get(pane->items, NULL, NULL, &width, &height);
   elm_scroller_child_size_get(pane->items, NULL, &content_height);
   if (content_height != pane->restore_scroll_content_height)
     {
        pane->restore_scroll_content_height = content_height;
        pane->restore_scroll_deadline = ecore_loop_time_get() + 0.15;
     }
   item = pane->restore_anchor ? pane->restore_anchor : pane->restore_neighbor;
   if (item)
     {
        if (!pane->restore_anchor_shown)
          {
             elm_genlist_item_show(item, ELM_GENLIST_ITEM_SCROLLTO_TOP);
             pane->restore_anchor_shown = EINA_TRUE;
             return ECORE_CALLBACK_RENEW;
          }
        track = elm_object_item_track(item);
        if (track)
          {
             evas_object_geometry_get(track, NULL, &row_y, NULL, NULL);
             elm_object_item_untrack(item);
             evas_object_geometry_get(pane->items, NULL, &view_y, NULL, NULL);
             elm_scroller_region_get(pane->items, NULL, &scroll_y, NULL, NULL);
             pane->restore_scroll_y = MAX(0, scroll_y + row_y - view_y -
                                             (pane->restore_anchor ? pane->restore_anchor_offset : 0));
             explore_pane_anchor_clear(pane);
          }
        else if (ecore_loop_time_get() < pane->restore_scroll_deadline)
          return ECORE_CALLBACK_RENEW;
     }

   /* Genlist lays out appended rows in batches after population completes. */
   if ((height <= 0 || pane->restore_scroll_y > content_height - height) &&
       ecore_loop_time_get() < pane->restore_scroll_deadline)
     return ECORE_CALLBACK_RENEW;

   elm_scroller_region_show(pane->items, pane->restore_scroll_x,
                             pane->restore_scroll_y, width, height);
   explore_pane_anchor_clear(pane);
   pane->restore_scroll = NULL;
   pane->restore_scroll_x = 0;
   pane->restore_scroll_y = 0;
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
explore_pane_populate(void *data)
{
   Explore_Pane *pane;
   Explore_Window *window;
   Eina_Bool grid;
   unsigned int i;

   pane = data;
   window = pane->window;
   grid = pane->items_grid;
   for (i = 0; pane->next_file && i < 128; i++)
     {
        Explore_File *file;
        Elm_Object_Item *item;

        file = eina_list_data_get(pane->next_file);
        pane->next_file = eina_list_next(pane->next_file);
        if (!window->settings.hidden && file->name[0] == '.' &&
            strcmp(pane->path, EXPLORE_TRASH_PATH)) continue;
        if (pane->filter && !strcasestr(file->name, pane->filter)) continue;
        pane->matches++;

        if (grid)
          item = elm_gengrid_item_append(pane->items, window->grid_class, file,
                                         explore_pane_selected, pane);
        else
          item = elm_genlist_item_append(pane->items, window->list_class, file, NULL,
                                         ELM_GENLIST_ITEM_NONE, explore_pane_selected, pane);
        if (item && pane->restore_anchor_path && !strcmp(file->path, pane->restore_anchor_path))
          pane->restore_anchor = item;
        if (item && pane->restore_neighbor_path && !strcmp(file->path, pane->restore_neighbor_path))
          pane->restore_neighbor = item;
        if (item && pane->restore_selection && eina_hash_find(pane->restore_selection, file->path))
          {
             pane->restoring_selection = EINA_TRUE;
             if (grid) elm_gengrid_item_selected_set(item, EINA_TRUE);
             else elm_genlist_item_selected_set(item, EINA_TRUE);
             pane->restoring_selection = EINA_FALSE;
          }
     }
   if (pane->next_file) return ECORE_CALLBACK_RENEW;
   if (pane->restore_selection)
     {
        eina_hash_free(pane->restore_selection);
        pane->restore_selection = NULL;
     }
   if (pane->restore_scroll_x || pane->restore_scroll_y)
     {
        pane->restore_scroll_content_height = 0;
        pane->restore_scroll_deadline = ecore_loop_time_get() + 0.15;
        pane->restore_scroll = ecore_timer_add(1.0 / 60.0, explore_pane_restore_scroll, pane);
     }
   pane->populate = NULL;
   explore_pane_readouts_update(window, NULL);
   if (pane->filter && pane == window->active) explore_pane_status(pane);
   return ECORE_CALLBACK_CANCEL;
}

void
explore_pane_select_all(Explore_Pane *pane)
{
   Elm_Object_Item *item;

   if (pane->populate)
     {
        ecore_idler_del(pane->populate);
        while (explore_pane_populate(pane)) {}
     }
   pane->restoring_selection = EINA_TRUE;
   if (pane->items_grid)
     for (item = elm_gengrid_first_item_get(pane->items); item; item = elm_gengrid_item_next_get(item))
       elm_gengrid_item_selected_set(item, EINA_TRUE);
   else
     for (item = elm_genlist_first_item_get(pane->items); item; item = elm_genlist_item_next_get(item))
       elm_genlist_item_selected_set(item, EINA_TRUE);
   pane->restoring_selection = EINA_FALSE;
}

static void
explore_pane_render_items(Explore_Pane *pane, Eina_Bool preserve_state)
{
   Explore_Window *window;
   Eina_Bool grid;

   window = pane->window;
   grid = window->view == EXPLORE_ICONS;
   if (!preserve_state || !pane->items || grid != pane->items_grid)
     {
        explore_pane_anchor_clear(pane);
        pane->restore_scroll_x = 0;
        pane->restore_scroll_y = 0;
     }
   else if (!pane->restore_scroll &&
            (!pane->populate || (!pane->restore_scroll_x && !pane->restore_scroll_y)))
     {
        explore_pane_anchor_clear(pane);
        elm_scroller_region_get(pane->items, &pane->restore_scroll_x,
                                &pane->restore_scroll_y, NULL, NULL);
        explore_pane_anchor_capture(pane);
     }
   pane->restore_anchor = NULL;
   pane->restore_neighbor = NULL;
   pane->restore_anchor_shown = EINA_FALSE;

   if (pane->restore_scroll)
     {
        ecore_timer_del(pane->restore_scroll);
        pane->restore_scroll = NULL;
     }

   window->list_class->item_style = explore_list_item_style(window);
   window->grid_class->item_style = window->widget_theme ? "explore" : "default";
   if (!preserve_state && pane->restore_selection)
     {
        eina_hash_free(pane->restore_selection);
        pane->restore_selection = NULL;
     }
   if (preserve_state && pane->items && !pane->restore_selection)
     {
        const Eina_List *selected, *node;
        Elm_Object_Item *item;
        const Explore_File *file;

        selected = explore_pane_selected_items(pane, NULL);
        if (selected) pane->restore_selection = eina_hash_string_superfast_new(NULL);
        if (pane->restore_selection)
          EINA_LIST_FOREACH(selected, node, item)
            {
               file = elm_object_item_data_get(item);
               eina_hash_add(pane->restore_selection, file->path, pane);
            }
     }
   if (pane->populate)
     {
        ecore_idler_del(pane->populate);
        pane->populate = NULL;
     }
   if (pane->items)
     {
        explore_transfer_pane_unbind(pane);
        elm_box_unpack(pane->box, pane->items);
        evas_object_del(pane->items);
     }
   if (grid)
     {
        static const int widths[] = { 115, 155, 195 };
        int width, gutter, r, g, b;
        const char *panel, *padding, *grid_style;

        pane->items = elm_gengrid_add(pane->box);
        grid_style = elm_layout_data_get(window->layout, "grid_style");
        if (grid_style) elm_object_style_set(pane->items, grid_style);
        width = widths[window->settings.icon_size[EXPLORE_ICONS]];
        panel = window->widget_theme ? elm_layout_data_get(window->layout, "panel") : NULL;
        padding = window->widget_theme ? elm_layout_data_get(window->layout, "icon_gutter") : NULL;
        pane->icon_gutter = 0;
        if (padding && sscanf(padding, "%d", &gutter) == 1 && gutter > 0 && gutter < width / 2)
          pane->icon_gutter = ELM_SCALE_SIZE(gutter);
        if (!elm_layout_data_get(window->layout, "retro_artwork") &&
            panel && sscanf(panel, "%d %d %d", &r, &g, &b) == 3)
          edje_object_color_class_set(elm_layout_edje_get(pane->items),
                                       "/bg/normal/scroller/base", r, g, b, 255,
                                       255, 255, 255, 255, 255, 255, 255, 255);

        elm_gengrid_item_size_set(pane->items, ELM_SCALE_SIZE(width),
                                  ELM_SCALE_SIZE(width * 3 / 4 + 14));
        elm_gengrid_multi_select_set(pane->items, EINA_TRUE);
        elm_gengrid_multi_select_mode_set(pane->items, ELM_OBJECT_MULTI_SELECT_MODE_WITH_CONTROL);
        elm_gengrid_align_set(pane->items, 0.0, 0.0);
     }
   else
     {
        pane->items = elm_genlist_add(pane->box);
        elm_genlist_multi_select_set(pane->items, EINA_TRUE);
        elm_genlist_multi_select_mode_set(pane->items, ELM_OBJECT_MULTI_SELECT_MODE_WITH_CONTROL);
     }

   if (elm_layout_data_get(window->layout, "retro_artwork"))
     {
        elm_object_style_set(pane->items, "explore/rails");
        edje_object_color_class_set(elm_layout_edje_get(pane->items),
                                    "/bg/normal/scroller/base", 0, 0, 0, 0,
                                    255, 255, 255, 255, 255, 255, 255, 255);
     }

   pane->items_grid = grid;
   evas_object_data_set(pane->items, "explore_pane", pane);
   evas_object_size_hint_weight_set(pane->items, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(pane->items, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_smart_callback_add(pane->items, "activated", explore_pane_open, pane);
   evas_object_smart_callback_add(pane->items, "focused", explore_pane_focus, pane);
   if (grid)
     evas_object_smart_callback_add(pane->items, "item,focused", explore_pane_selected, pane);
   else
     evas_object_smart_callback_add(pane->items, "item,focused", explore_pane_readout_focused, pane);
   evas_object_smart_callback_add(pane->items, "unselected", explore_pane_readout_unselected, pane);
   evas_object_smart_callback_add(pane->items, "clicked,right", explore_context_show, pane);
   evas_object_event_callback_add(pane->items, EVAS_CALLBACK_MOUSE_UP, explore_context_empty, pane);
   evas_object_event_callback_add(pane->items, EVAS_CALLBACK_KEY_DOWN, explore_pane_type_to_search, pane);
   explore_transfer_pane_bind(pane);
   elm_box_pack_end(pane->box, pane->items);
   evas_object_show(pane->items);

   pane->matches = 0;
   pane->next_file = pane->files;
   if (explore_pane_populate(pane))
     pane->populate = ecore_idler_add(explore_pane_populate, pane);
}

void
explore_pane_render(Explore_Pane *pane)
{
   explore_pane_render_items(pane, EINA_TRUE);
   explore_pane_readouts_update(pane->window, NULL);
}

static void explore_pane_load(Explore_Pane *pane, const char *path, Eina_Bool refresh);

static void
explore_pane_changed(void *data)
{
   Explore_Pane *pane;

   pane = data;
   if (pane->load || pane->selection_outline || explore_application_dragging(pane->window))
     pane->dirty = EINA_TRUE;
   else if (pane->path)
     {
        pane->dirty = EINA_FALSE;
        explore_pane_load(pane, pane->path, EINA_TRUE);
     }
}

void
explore_pane_refresh(Explore_Pane *pane)
{
   explore_pane_changed(pane);
}

static void
explore_refresh_parent(Explore_Window *window, const char *path, size_t length)
{
   Explore_Pane *pane;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     {
        pane = &window->panes[i];
        if (pane->path && strlen(pane->path) == length && !strncmp(pane->path, path, length))
          explore_pane_refresh(pane);
     }
}

void
explore_windows_refresh_parent(Explore_Window *window, const char *path)
{
   const Eina_List *windows, *node;
   Explore_Window *browser;
   const char *slash;
   size_t length;

   if (!path || path[0] != '/') return;
   slash = strrchr(path, '/');
   length = slash == path ? 1 : (size_t)(slash - path);
   windows = explore_application_windows(window);
   if (!windows) explore_refresh_parent(window, path, length);
   EINA_LIST_FOREACH(windows, node, browser)
     explore_refresh_parent(browser, path, length);
}

static void
explore_trash_refresh_browser(Explore_Window *window)
{
   unsigned int i;
   Explore_Pane *pane;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     {
        pane = &window->panes[i];
        if (pane->path && !strcmp(pane->path, EXPLORE_TRASH_PATH)) explore_pane_refresh(pane);
     }
}

void
explore_trash_refresh(Explore_Window *window)
{
   const Eina_List *windows, *node;
   Explore_Window *browser;

   windows = explore_application_windows(window);
   if (!windows) explore_trash_refresh_browser(window);
   EINA_LIST_FOREACH(windows, node, browser)
     explore_trash_refresh_browser(browser);
}

static void
explore_pane_history_record(Explore_Pane *pane)
{
   const char *current;
   char *path;

   current = eina_list_data_get(pane->history_current);

   if (pane->history_target)
     {
        pane->history_current = pane->history_target;
        pane->history_target = NULL;
        return;
     }
   if (current && !strcmp(current, pane->path)) return;
   path = strdup(pane->path);
   if (!path) return;
   while (eina_list_next(pane->history_current))
     {
        Eina_List *entry;

        entry = eina_list_next(pane->history_current);

        free(eina_list_data_get(entry));
        pane->history = eina_list_remove_list(pane->history, entry);
     }
   pane->history = eina_list_append(pane->history, path);
   if (eina_list_last_data_get(pane->history) != path)
     {
        free(path);
        return;
     }
   pane->history_current = eina_list_last(pane->history);
   if (eina_list_count(pane->history) > EXPLORE_PANE_HISTORY_LIMIT)
     {
        free(eina_list_data_get(pane->history));
        pane->history = eina_list_remove_list(pane->history, pane->history);
     }
}

void
explore_pane_history_go(Explore_Pane *pane, Eina_Bool forward)
{
   Eina_List *target;

   if (pane->load || !pane->history_current) return;
   target = forward ? eina_list_next(pane->history_current) : eina_list_prev(pane->history_current);
   if (!target) return;
   pane->history_target = target;
   pane->dirty = EINA_FALSE;
   explore_pane_load(pane, eina_list_data_get(target), EINA_FALSE);
}

static void
explore_pane_loaded(void *owner, void *data)
{
   Explore_Pane *pane;
   Explore_Directory *directory;
   Eina_Bool dirty, path_changed, navigated;
   Eina_List *old_files;

   pane = owner;
   directory = data;
   dirty = pane->dirty;
   if (directory->refresh &&
       (pane->selection_outline || explore_application_dragging(pane->window)))
     {
        pane->dirty = EINA_TRUE;
        return;
     }
   pane->dirty = EINA_FALSE;
   if (directory->error)
     {
        char *message;

        if (!directory->refresh) pane->history_target = NULL;
        if (pane == pane->window->active &&
            asprintf(&message, "%s: %s", directory->requested,
                     strerror(directory->error)) >= 0)
          {
             explore_status_set(pane->window, message);
             free(message);
          }
        if (directory->refresh && (directory->error == ENOENT || directory->error == ENOTDIR))
          {
             const char *slash;
             char *parent;

             slash = strrchr(pane->path, '/');
             if (slash && slash[1])
               {
                  parent = slash == pane->path ? strdup("/") :
                                                 strndup(pane->path, slash - pane->path);
                  if (parent)
                    {
                       explore_pane_go(pane, parent);
                       free(parent);
                    }
               }
          }
        else if (dirty && !directory->refresh)
          explore_pane_changed(pane);
        return;
     }

   path_changed = !pane->path || strcmp(pane->path, directory->path);
   navigated = pane->path && path_changed && !directory->refresh;
   if (path_changed)
     {
        explore_watch_free(pane->watch);
        pane->watch = strcmp(directory->path, EXPLORE_TRASH_PATH) ?
          explore_watch_add(directory->path, explore_pane_changed, pane) : NULL;
        dirty = !!pane->watch;
     }
   else if (!explore_watch_active(pane->watch) && strcmp(directory->path, EXPLORE_TRASH_PATH))
     {
        explore_watch_free(pane->watch);
        pane->watch = explore_watch_add(directory->path, explore_pane_changed, pane);
     }
   free(pane->path);
   pane->path = directory->path;
   directory->path = NULL;
   if (!directory->refresh)
     {
        char *markup;

        free(pane->filter);
        pane->filter = NULL;
        elm_entry_entry_set(pane->filter_entry, "");
        explore_pane_history_record(pane);
        if (pane == &pane->window->panes[0]) explore_previews_reset(pane->window->previews);
        markup = elm_entry_utf8_to_markup(pane->path);
        elm_entry_entry_set(pane->path_entry, markup);
        free(markup);
     }

   /* Item callbacks still reference the previous model while widgets are destroyed. */
   old_files = pane->files;
   pane->files = directory->files;
   pane->count = directory->count;
   pane->visible = directory->visible;
   directory->files = NULL;
   explore_pane_render_items(pane, directory->refresh);
   explore_directory_free(old_files);
   if (pane == pane->window->active)
     {
        explore_navigation_update(pane->window);
        explore_pane_status(pane);
     }
   if (navigated)
     elm_layout_signal_emit(pane->window->layout, "explore,directory,changed", "explore");
   explore_pane_readouts_update(pane->window, NULL);
   if (dirty) explore_pane_changed(pane);
}

static void
explore_pane_load(Explore_Pane *pane, const char *path, Eina_Bool refresh)
{
   Explore_Directory *directory;

   directory = explore_directory_new(path, explore_previews_path(pane->window->previews),
                                                        refresh);

   if (!directory ||
       !explore_job_start(&pane->load, explore_directory_load, explore_pane_loaded,
                          explore_directory_destroy, pane, directory))
     {
        if (!refresh) pane->history_target = NULL;
        if (pane == pane->window->active)
          explore_status_set(pane->window, _("Could not start directory load"));
     }
   else if (!refresh && pane == pane->window->active)
     explore_status_set(pane->window, _("Loading…"));
}

void
explore_pane_go(Explore_Pane *pane, const char *path)
{
   pane->dirty = EINA_FALSE;
   pane->history_target = NULL;
   explore_pane_load(pane, path, EINA_FALSE);
}

static void
explore_path_activate(void *data, Evas_Object *obj, void *event_info EINA_UNUSED)
{
   Explore_Pane *pane;
   char *path;
   char *relative;

   pane = data;
   path = elm_entry_markup_to_utf8(elm_entry_entry_get(obj));

   if (!path || !*path)
     {
        free(path);
        return;
     }
   pane->window->active = pane;
   if (*path == '/' || !pane->path || !strcmp(path, EXPLORE_TRASH_PATH))
     explore_pane_go(pane, path);
   else if (asprintf(&relative, "%s/%s", pane->path, path) >= 0)
     {
        explore_pane_go(pane, relative);
        free(relative);
     }
   free(path);
}

static void
explore_pane_focus(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Pane *pane;

   pane = data;

   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_pane_status(pane);
   explore_pane_readouts_update(pane->window, NULL);
}

static void
explore_pane_filter_changed(void *data, Evas_Object *entry, void *event EINA_UNUSED)
{
   Explore_Pane *pane = data;
   char *filter = elm_entry_markup_to_utf8(elm_entry_entry_get(entry));

   if (!filter) return;
   free(pane->filter);
   pane->filter = NULL;
   if (filter[0]) pane->filter = filter;
   else free(filter);
   if (pane->items) explore_pane_render_items(pane, EINA_FALSE);
   explore_pane_status(pane);
}

static void
explore_pane_filter_activate(void *data, Evas_Object *entry EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane = data;

   if (pane->items) elm_object_focus_set(pane->items, EINA_TRUE);
}

static void
explore_pane_filter_hide(Explore_Pane *pane)
{
   Evas_Object *entry = pane->filter_entry;

   elm_box_unpack(pane->box, entry);
   evas_object_hide(entry);
   if (pane->filter)
     {
        elm_entry_entry_set(entry, "");
        explore_pane_filter_changed(pane, entry, NULL);
     }
   explore_pane_filter_activate(pane, entry, NULL);
}

static void
explore_pane_filter_key(void *data, Evas *canvas EINA_UNUSED,
                        Evas_Object *entry EINA_UNUSED, void *event)
{
   Evas_Event_Key_Down *key = event;

   if (strcmp(key->keyname, "Escape")) return;
   key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   explore_pane_filter_hide(data);
}

void
explore_pane_filter_show(Explore_Pane *pane)
{
   Evas_Object *entry = pane->filter_entry;

   if (!evas_object_visible_get(entry))
     {
        if (pane->items) elm_box_pack_before(pane->box, entry, pane->items);
        else elm_box_pack_end(pane->box, entry);
        evas_object_show(entry);
     }
   elm_object_focus_set(entry, EINA_TRUE);
   elm_entry_select_all(entry);
}

void
explore_pane_filter_toggle(Explore_Pane *pane)
{
   if (evas_object_visible_get(pane->filter_entry)) explore_pane_filter_hide(pane);
   else explore_pane_filter_show(pane);
}

static void
explore_pane_type_to_search(void *data, Evas *canvas EINA_UNUSED,
                           Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane = data;
   Evas_Event_Key_Down *key = event;
   char *markup;

   if ((key->event_flags & EVAS_EVENT_FLAG_ON_HOLD) ||
       !key->string || (unsigned char)key->string[0] <= ' ' || key->string[0] == 0x7f ||
       evas_key_modifier_is_set(key->modifiers, "Control") ||
       evas_key_modifier_is_set(key->modifiers, "Alt") ||
       evas_key_modifier_is_set(key->modifiers, "Super")) return;

   markup = elm_entry_utf8_to_markup(key->string);
   if (!markup) return;
   key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   explore_pane_filter_show(pane);
   elm_entry_entry_set(pane->filter_entry, markup);
   elm_entry_cursor_end_set(pane->filter_entry);
   free(markup);
   explore_pane_filter_changed(pane, pane->filter_entry, NULL);
}

void
explore_pane_init(Explore_Window *window, Explore_Pane *pane)
{
   pane->window = window;
   pane->box = elm_box_add(window->split);
   evas_object_size_hint_weight_set(pane->box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(pane->box, EVAS_HINT_FILL, EVAS_HINT_FILL);
   pane->path_entry = elm_entry_add(pane->box);
   elm_entry_single_line_set(pane->path_entry, EINA_TRUE);
   elm_entry_scrollable_set(pane->path_entry, EINA_TRUE);
   elm_entry_input_panel_layout_set(pane->path_entry, ELM_INPUT_PANEL_LAYOUT_URL);
   elm_object_part_text_set(pane->path_entry, "guide", _("Location"));
   evas_object_size_hint_weight_set(pane->path_entry, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(pane->path_entry, EVAS_HINT_FILL, 0.5);
   evas_object_smart_callback_add(pane->path_entry, "activated", explore_path_activate, pane);
   evas_object_smart_callback_add(pane->path_entry, "focused", explore_pane_focus, pane);
   elm_box_pack_end(pane->box, pane->path_entry);
   evas_object_show(pane->path_entry);
   pane->filter_entry = elm_entry_add(pane->box);
   elm_entry_single_line_set(pane->filter_entry, EINA_TRUE);
   elm_entry_scrollable_set(pane->filter_entry, EINA_TRUE);
   elm_object_part_text_set(pane->filter_entry, "guide", _("Search this folder"));
   evas_object_size_hint_weight_set(pane->filter_entry, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(pane->filter_entry, EVAS_HINT_FILL, 0.5);
   evas_object_smart_callback_add(pane->filter_entry, "changed,user", explore_pane_filter_changed, pane);
   evas_object_smart_callback_add(pane->filter_entry, "activated", explore_pane_filter_activate, pane);
   evas_object_smart_callback_add(pane->filter_entry, "focused", explore_pane_focus, pane);
   evas_object_event_callback_add(pane->filter_entry, EVAS_CALLBACK_KEY_DOWN, explore_pane_filter_key, pane);
   evas_object_show(pane->box);
}

void
explore_item_classes_init(Explore_Window *window)
{
   window->list_class = elm_genlist_item_class_new();
   window->list_class->item_style = "default";
   window->list_class->func.text_get = explore_item_text;
   window->list_class->func.content_get = explore_item_icon;
   window->grid_class = elm_gengrid_item_class_new();
   window->grid_class->item_style = window->widget_theme ? "explore" : "default";
   window->grid_class->func.text_get = explore_item_text;
   window->grid_class->func.content_get = explore_item_icon;
}

void
explore_pane_clear(Explore_Pane *pane)
{
   char *path;

   explore_transfer_pane_unbind(pane);
   EINA_LIST_FREE(pane->history, path) free(path);
   if (pane->restore_scroll) ecore_timer_del(pane->restore_scroll);
   explore_pane_anchor_clear(pane);
   if (pane->populate) ecore_idler_del(pane->populate);
   explore_job_cancel(&pane->load);
   explore_watch_free(pane->watch);
   free(pane->path);
   free(pane->filter);
   if (pane->restore_selection) eina_hash_free(pane->restore_selection);
}
