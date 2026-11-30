#define _GNU_SOURCE
#include "explore_window.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "explore_process.h"
#include "explore_properties.h"
#include "explore_places.h"
#include "explore_clipboard.h"
#include "explore_delete.h"

static char *
explore_item_text(void *data, Evas_Object *obj EINA_UNUSED, const char *part)
{
   const Explore_File *file = data;

   if (strcmp(part, "elm.text")) return NULL;
   return elm_entry_utf8_to_markup(file->name);
}

static Evas_Object *
explore_item_icon(void *data, Evas_Object *obj, const char *part)
{
   const Explore_File *file = data;
   Explore_Pane *pane = evas_object_data_get(obj, "explore_pane");

   if (strcmp(part, "elm.swallow.icon")) return NULL;
   const char *thumbnail = explore_previews_request(pane->window->previews, file);
   Evas_Object *image = NULL;

   if (thumbnail)
     {
        image = elm_image_add(obj);
        if (!elm_image_file_set(image, thumbnail, NULL))
          {
             evas_object_del(image);
             image = NULL;
          }
     }
   if (!image)
     image = explore_icon_add(pane->window, obj, file->directory ? "folder" : "file");
   if (pane->window->view != EXPLORE_ICONS)
     {
        static const int sizes[] = { 20, 30, 48 };
        int size = ELM_SCALE_SIZE(sizes[pane->window->settings.icon_size[pane->window->view]]);

        evas_object_size_hint_min_set(image, size, size);
        evas_object_size_hint_max_set(image, size, size);
     }
   return image;
}

void
explore_pane_status(Explore_Pane *pane)
{
   char message[64];
   unsigned int count = pane->window->settings.hidden ? pane->count : pane->visible;

   snprintf(message, sizeof(message), "%u %s", count, count == 1 ? "item" : "items");
   explore_status_set(pane->window, message);
}

static void
explore_pane_selected(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Pane *pane = data;
   const Explore_File *file = elm_object_item_data_get(event_info);

   if (pane->restoring_selection || !file) return;
   free(pane->selected_path);
   pane->selected_path = strdup(file->path);
   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_status_set(pane->window, file->name);
}

static void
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
     explore_status_set(pane->window, "Could not start xdg-open");
}

static void
explore_pane_open(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   const Explore_File *file = elm_object_item_data_get(event_info);

   if (file) explore_open_path(data, file->path, file->directory);
}

static void
explore_context_open(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane = data;

   explore_open_path(pane, pane->window->context_path, pane->window->context_directory);
}

static void
explore_context_properties(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_properties_show(window, window->context_path);
}

Evas_Object *
explore_context_at(Explore_Window *window, Evas_Object *anchor, const char *path)
{
   char *copy = strdup(path);
   int x, y;

   if (!copy) return NULL;
   if (window->context) evas_object_del(window->context);
   free(window->context_path);
   window->context_path = copy;
   window->context_directory = EINA_FALSE;
   window->context = elm_menu_add(window->win);
   elm_menu_parent_set(window->context, window->layout);
   evas_pointer_canvas_xy_get(evas_object_evas_get(anchor), &x, &y);
   elm_menu_move(window->context, x, y);
   return window->context;
}

static void
explore_context_cut(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_clipboard_copy(window, window->context_path, EINA_TRUE);
}

static void
explore_context_copy(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_clipboard_copy(window, window->context_path, EINA_FALSE);
}

static void
explore_context_paste(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Pane *pane = data;

   explore_clipboard_paste(pane->window, pane->window->context_directory ?
                          pane->window->context_path : pane->path);
}

static void
explore_context_delete(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_delete_confirm(window, window->context_path, &window->context_info);
}

static void
explore_context_show(void *data, Evas_Object *obj, void *event_info)
{
   Explore_Pane *pane = data;
   Explore_Window *window = pane->window;
   const Explore_File *file = elm_object_item_data_get(event_info);
   Evas_Object *menu;

   if (!file || !(menu = explore_context_at(window, obj, file->path))) return;
   window->context_directory = file->directory;
   window->context_info = file->entry_info;
   window->active = pane;
   explore_navigation_update(window);
   elm_menu_item_add(menu, NULL, NULL, "Open", explore_context_open, pane);
   elm_menu_item_add(menu, NULL, NULL, "Cut", explore_context_cut, window);
   elm_menu_item_add(menu, NULL, NULL, "Copy", explore_context_copy, window);
   elm_menu_item_add(menu, NULL, NULL, file->directory ? "Paste Into Folder" : "Paste",
                     explore_context_paste, pane);
   elm_menu_item_add(menu, NULL, NULL, "Delete…", explore_context_delete, window);
   elm_menu_item_add(menu, NULL, NULL, "File Details", explore_context_properties, window);
   if (file->directory)
     elm_menu_item_add(menu, NULL, NULL,
                       explore_favorite_contains(window, file->path) ?
                       "Remove from Favorites" : "Add to Favorites", explore_favorite_select, window);
   evas_object_show(menu);
}

static void
explore_context_empty(void *data, Evas *canvas EINA_UNUSED, Evas_Object *obj, void *event)
{
   Explore_Pane *pane = data;
   Explore_Window *window = pane->window;
   Evas_Event_Mouse_Up *mouse = event;
   Evas_Object *menu;

   if (mouse->button != 3 || !pane->path ||
       explore_pane_file_at(pane, mouse->canvas.x, mouse->canvas.y)) return;
   menu = explore_context_at(window, obj, pane->path);
   if (!menu) return;
   window->active = pane;
   explore_navigation_update(window);
   elm_menu_item_add(menu, NULL, NULL, "Paste", explore_context_paste, pane);
   evas_object_show(menu);
}

static Eina_Bool
explore_pane_populate(void *data)
{
   Explore_Pane *pane = data;
   Explore_Window *window = pane->window;
   Eina_Bool grid = window->view == EXPLORE_ICONS;

   for (unsigned int i = 0; pane->next_file && i < 128; i++)
     {
        Explore_File *file = eina_list_data_get(pane->next_file);

        pane->next_file = eina_list_next(pane->next_file);
        if (!window->settings.hidden && file->name[0] == '.') continue;
        Elm_Object_Item *item;

        if (grid)
          item = elm_gengrid_item_append(pane->items, window->grid_class, file,
                                         explore_pane_selected, pane);
        else
          item = elm_genlist_item_append(pane->items, window->list_class, file, NULL,
                                         ELM_GENLIST_ITEM_NONE, explore_pane_selected, pane);
        if (item && pane->selected_path && !strcmp(file->path, pane->selected_path))
          {
             pane->selection_found = EINA_TRUE;
             pane->restoring_selection = EINA_TRUE;
             if (grid) elm_gengrid_item_selected_set(item, EINA_TRUE);
             else elm_genlist_item_selected_set(item, EINA_TRUE);
             pane->restoring_selection = EINA_FALSE;
          }
     }
   if (pane->next_file) return ECORE_CALLBACK_RENEW;
   if (!pane->selection_found)
     {
        free(pane->selected_path);
        pane->selected_path = NULL;
     }
   pane->populate = NULL;
   return ECORE_CALLBACK_CANCEL;
}

void
explore_pane_render(Explore_Pane *pane)
{
   Explore_Window *window = pane->window;
   Eina_Bool grid = window->view == EXPLORE_ICONS;
   const char *style = window->settings.theme ? "explore" : "default";

   window->list_class->item_style = style;
   window->grid_class->item_style = style;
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
        pane->items = elm_gengrid_add(pane->box);
        static const int widths[] = { 115, 155, 195 };
        int width = widths[window->settings.icon_size[EXPLORE_ICONS]];

        elm_gengrid_item_size_set(pane->items, ELM_SCALE_SIZE(width),
                                  ELM_SCALE_SIZE(width * 3 / 4));
        elm_gengrid_align_set(pane->items, 0.0, 0.0);
     }
   else
     pane->items = elm_genlist_add(pane->box);

   evas_object_data_set(pane->items, "explore_pane", pane);
   evas_object_size_hint_weight_set(pane->items, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(pane->items, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_smart_callback_add(pane->items, "activated", explore_pane_open, pane);
   evas_object_smart_callback_add(pane->items, "clicked,right", explore_context_show, pane);
   evas_object_event_callback_add(pane->items, EVAS_CALLBACK_MOUSE_UP, explore_context_empty, pane);
   explore_transfer_pane_bind(pane);
   elm_box_pack_end(pane->box, pane->items);
   evas_object_show(pane->items);

   pane->selection_found = EINA_FALSE;
   pane->next_file = pane->files;
   if (explore_pane_populate(pane))
     pane->populate = ecore_idler_add(explore_pane_populate, pane);
}

static void explore_pane_load(Explore_Pane *pane, const char *path, Eina_Bool refresh);

static void
explore_pane_changed(void *data)
{
   Explore_Pane *pane = data;

   if (pane->load) pane->dirty = EINA_TRUE;
   else if (pane->path) explore_pane_load(pane, pane->path, EINA_TRUE);
}

void
explore_pane_refresh(Explore_Pane *pane)
{
   explore_pane_changed(pane);
}

static void
explore_pane_history_record(Explore_Pane *pane)
{
   const char *current = eina_list_data_get(pane->history_current);
   char *path;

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
        Eina_List *entry = eina_list_next(pane->history_current);

        free(eina_list_data_get(entry));
        pane->history = eina_list_remove_list(pane->history, entry);
     }
   pane->history = eina_list_append(pane->history, path);
   if (eina_list_last_data_get(pane->history) == path)
     pane->history_current = eina_list_last(pane->history);
   else
     free(path);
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
   Explore_Pane *pane = owner;
   Explore_Directory *directory = data;
   Eina_Bool dirty = pane->dirty;

   pane->dirty = EINA_FALSE;
   if (directory->error)
     {
        if (!directory->refresh) pane->history_target = NULL;
        char *message;

        if (pane == pane->window->active &&
            asprintf(&message, "%s: %s", directory->requested,
                     strerror(directory->error)) >= 0)
          {
             explore_status_set(pane->window, message);
             free(message);
          }
        if (directory->refresh && (directory->error == ENOENT || directory->error == ENOTDIR))
          {
             const char *slash = strrchr(pane->path, '/');

             if (slash && slash[1])
               {
                  char *parent = slash == pane->path ? strdup("/") :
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

   if (!pane->path || strcmp(pane->path, directory->path))
     {
        explore_watch_free(pane->watch);
        pane->watch = explore_watch_add(directory->path, explore_pane_changed, pane);
        dirty = !!pane->watch;
     }
   free(pane->path);
   pane->path = directory->path;
   directory->path = NULL;
   if (!directory->refresh)
     {
        explore_pane_history_record(pane);
        free(pane->selected_path);
        pane->selected_path = NULL;
        if (pane == &pane->window->panes[0]) explore_previews_reset(pane->window->previews);
        char *markup = elm_entry_utf8_to_markup(pane->path);

        elm_entry_entry_set(pane->path_entry, markup);
        free(markup);
     }

   /* Item callbacks still reference the previous model while widgets are destroyed. */
   Eina_List *old_files = pane->files;
   pane->files = directory->files;
   pane->count = directory->count;
   pane->visible = directory->visible;
   directory->files = NULL;
   explore_pane_render(pane);
   explore_directory_free(old_files);
   if (pane == pane->window->active)
     {
        explore_navigation_update(pane->window);
        explore_pane_status(pane);
     }
   if (dirty) explore_pane_changed(pane);
}

static void
explore_pane_load(Explore_Pane *pane, const char *path, Eina_Bool refresh)
{
   Explore_Directory *directory = explore_directory_new(path, explore_previews_path(pane->window->previews),
                                                        refresh);

   if (!directory ||
       !explore_job_start(&pane->load, explore_directory_load, explore_pane_loaded,
                          explore_directory_destroy, pane, directory))
     {
        if (!refresh) pane->history_target = NULL;
        if (pane == pane->window->active)
          explore_status_set(pane->window, "Could not start directory load");
     }
   else if (!refresh && pane == pane->window->active)
     explore_status_set(pane->window, "Loading…");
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
   Explore_Pane *pane = data;
   char *path = elm_entry_markup_to_utf8(elm_entry_entry_get(obj));
   char *relative;

   if (!path || !*path)
     {
        free(path);
        return;
     }
   pane->window->active = pane;
   if (*path == '/' || !pane->path)
     explore_pane_go(pane, path);
   else if (asprintf(&relative, "%s/%s", pane->path, path) >= 0)
     {
        explore_pane_go(pane, relative);
        free(relative);
     }
   free(path);
}

static void
explore_path_focus(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Pane *pane = data;

   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_pane_status(pane);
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
   elm_object_part_text_set(pane->path_entry, "guide", "Location");
   evas_object_size_hint_weight_set(pane->path_entry, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(pane->path_entry, EVAS_HINT_FILL, 0.5);
   evas_object_smart_callback_add(pane->path_entry, "activated", explore_path_activate, pane);
   evas_object_smart_callback_add(pane->path_entry, "focused", explore_path_focus, pane);
   elm_box_pack_end(pane->box, pane->path_entry);
   evas_object_show(pane->path_entry);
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
   window->grid_class->item_style = "default";
   window->grid_class->func.text_get = explore_item_text;
   window->grid_class->func.content_get = explore_item_icon;
}

void
explore_pane_clear(Explore_Pane *pane)
{
   char *path;

   explore_transfer_pane_unbind(pane);
   EINA_LIST_FREE(pane->history, path) free(path);
   if (pane->populate) ecore_idler_del(pane->populate);
   explore_job_cancel(&pane->load);
   explore_watch_free(pane->watch);
   explore_directory_free(pane->files);
   free(pane->path);
   free(pane->selected_path);
}
