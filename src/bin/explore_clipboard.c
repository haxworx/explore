#define _GNU_SOURCE
#define EFL_BETA_API_SUPPORT
#include <Efl_Ui.h>

#include "explore_clipboard.h"
#include "explore_config.h"
#if EXPLORE_HAVE_ECORE_X
#include <Ecore_X.h>
#endif
#include "explore_transfer.h"
#include "explore_places.h"
#include "explore_delete.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
   Explore_Window *window;
   char *directory;
   Eina_Bool drop;
} Explore_Clipboard_Request;

static const char *explore_clipboard_types[] = {
   "x-special/gnome-copied-files", "application/x-gnome-copied-files",
   "text/uri-list", "text/plain;charset=utf-8", NULL
};

static unsigned int
explore_clipboard_seat(Evas_Object *obj)
{
   Evas_Device *seat = evas_default_device_get(evas_object_evas_get(obj), EVAS_DEVICE_CLASS_SEAT);

   return seat ? evas_device_seat_id_get(seat) : 0;
}

/* EFL's X11 backend can report ownership changes without a widget owner. */
static int
explore_clipboard_x11_owner(Explore_Window *window EINA_UNUSED)
{
#if EXPLORE_HAVE_ECORE_X
   Ecore_X_Window native = elm_win_xwindow_get(window->win);

   if (native)
     return ecore_x_selection_owner_get(ECORE_X_ATOM_SELECTION_CLIPBOARD) == native;
#endif
   return -1;
}

static const char explore_clipboard_cut_marker[] = "# Explore cut";
static const char explore_clipboard_x11_comment[] = " //..//";

static void
explore_clipboard_reset(Explore_Window *window)
{
   free(window->clipboard_uri);
   window->clipboard_uri = NULL;
   window->clipboard_cut = EINA_FALSE;
   window->clipboard_generation++;
}

static void
explore_clipboard_changed(void *data, const Efl_Event *event)
{
   Explore_Window *window = data;
   const Efl_Ui_Wm_Selection_Changed *change = event->info;

   if (change->buffer == EFL_UI_CNP_BUFFER_COPY_AND_PASTE &&
       change->caused_by != window->win && explore_clipboard_x11_owner(window) != 1)
     explore_clipboard_reset(window);
}

static void
explore_pane_drag_done(void *data, const Efl_Event *event EINA_UNUSED)
{
   Explore_Window *window = data;

   window->dragging = EINA_FALSE;
   free(window->native_drag_uri);
   window->native_drag_uri = NULL;
}

void
explore_clipboard_bind(Explore_Window *window)
{
   efl_event_callback_add(window->win, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED,
                          explore_clipboard_changed, window);
   efl_event_callback_add(window->win, EFL_UI_DND_EVENT_DRAG_FINISHED,
                          explore_pane_drag_done, window);
}

void
explore_clipboard_copy(Explore_Window *window, const char *path, Eina_Bool cut)
{
   char *uri = explore_file_uri_encode(path);
   Eina_Content *content;

   if (!uri) return;
   if (cut)
     {
        char *selection;

        if (asprintf(&selection, "%s\r\n%s", explore_clipboard_cut_marker, uri) < 0)
          {
             free(uri);
             return;
          }
        content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL(selection), "text/uri-list");
        free(selection);
     }
   else content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL(uri), "text/uri-list");
   if (!content)
     {
        free(uri);
        return;
     }
   explore_clipboard_reset(window);
   efl_ui_selection_set(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, content,
                         explore_clipboard_seat(window->win));
   window->clipboard_uri = uri;
   window->clipboard_cut = cut;
   explore_status_set(window, cut ? "Cut to clipboard" : "Copied to clipboard");
}

static void
explore_transfer_done(void *owner, void *data)
{
   Explore_Window *window = owner;
   const Explore_Transfer *transfer = data;
   char *message = NULL;

   if (transfer->recovery)
     {
        if (asprintf(&message, "Original retained at %s", transfer->recovery) < 0)
          message = NULL;
     }
   else if (transfer->error)
     {
        const char *failed = transfer->failed ? strrchr(transfer->failed, '/') : NULL;
        const char *reason = strerror(transfer->error);

        if (asprintf(&message, "%s%s%s", failed ? failed + 1 : "Transfer",
                     failed ? ": " : " failed: ", reason) < 0)
          message = NULL;
     }
   else
     {
        if (asprintf(&message, "%s %u %s", transfer->move ? "Moved" : "Copied",
                     transfer->completed, transfer->completed == 1 ? "item" : "items") < 0)
          message = NULL;
        if (transfer->move && window->clipboard_cut &&
            window->clipboard_generation == window->transfer_generation)
          {
             explore_clipboard_reset(window);
             efl_ui_selection_clear(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE,
                                    explore_clipboard_seat(window->win));
          }
     }
   if (message)
     {
        explore_status_set(window, message);
        free(message);
     }
}

static Eina_Bool
explore_transfer_start(Explore_Window *window, const char *uri, size_t length,
                       const char *directory, Eina_Bool move, Eina_Bool own)
{
   Explore_Transfer *transfer;

   if (window->transfer_job)
     {
        explore_status_set(window, "A file transfer is already running");
        return EINA_FALSE;
     }
   transfer = explore_transfer_new(uri, length, directory, move);
   if (!transfer)
     {
        explore_status_set(window, "The selection has no local files");
        return EINA_FALSE;
     }
   if (!explore_job_start(&window->transfer_job, explore_transfer_run,
                          explore_transfer_done, explore_transfer_free, window, transfer))
     {
        explore_status_set(window, "Could not start file transfer");
        return EINA_FALSE;
     }
   window->transfer_generation = own ? window->clipboard_generation : 0;
   explore_status_set(window, move ? "Moving files…" : "Copying files…");
   return EINA_TRUE;
}

static Eina_Value
explore_clipboard_received(Eo *obj EINA_UNUSED, void *data, const Eina_Value value)
{
   Explore_Clipboard_Request *request = data;
   Explore_Window *window = request->window;
   Eina_Content *content = eina_value_to_content(&value);
   Eina_Slice bytes = eina_content_data_get(content);
   const char *uri = bytes.mem;
   size_t length = bytes.len;
   Eina_Bool move = EINA_FALSE;

   if (!uri || !length)
     {
        explore_status_set(window, "The selection has no local files");
        return EINA_VALUE_EMPTY;
     }
   while (length && !uri[length - 1]) length--;
   if (!request->drop)
     {
        const char *type = eina_content_type_get(content);

        if (!strcmp(type, "x-special/gnome-copied-files") ||
            !strcmp(type, "application/x-gnome-copied-files"))
          {
             if (length >= 4 && !memcmp(uri, "cut\n", 4))
               {
                  uri += 4;
                  length -= 4;
                  move = EINA_TRUE;
               }
             else if (length >= 5 && !memcmp(uri, "copy\n", 5))
               {
                  uri += 5;
                  length -= 5;
               }
          }
        else if (!strcmp(type, "text/uri-list"))
          {
             const char *line = uri;
             const char *end = memchr(uri, '\n', length);
             size_t comment = sizeof(explore_clipboard_x11_comment) - 1;
             size_t marker = sizeof(explore_clipboard_cut_marker) - 1;

             if (end && (size_t)(end - line) >= comment &&
                 !memcmp(line, explore_clipboard_x11_comment, comment))
               line += comment;
             if (end && (size_t)(end - line) >= marker &&
                 !memcmp(line, explore_clipboard_cut_marker, marker) &&
                 (line + marker == end || (line + marker + 1 == end && end[-1] == '\r')))
               {
                  move = EINA_TRUE;
                  length -= end + 1 - uri;
                  uri = end + 1;
               }
          }

     }
   explore_transfer_start(window, uri, length, request->directory, move, EINA_FALSE);
   return EINA_VALUE_EMPTY;
}

static Eina_Value
explore_clipboard_error(Eo *obj EINA_UNUSED, void *data, Eina_Error error)
{
   Explore_Clipboard_Request *request = data;

   if (error != ECANCELED && request->window->win)
     explore_status_set(request->window, "The selection has no local files");
   return EINA_VALUE_EMPTY;
}

static void
explore_clipboard_request_free(Eo *obj EINA_UNUSED, void *data,
                               const Eina_Future *future EINA_UNUSED)
{
   Explore_Clipboard_Request *request = data;

   free(request->directory);
   free(request);
}

static void
explore_clipboard_request(Explore_Window *window, const char *directory,
                          Evas_Object *drop, unsigned int seat)
{
   Explore_Clipboard_Request *request;
   Eina_Iterator *types;
   Eina_Future *future;

   if (!directory) return;
   request = calloc(1, sizeof(*request));
   if (!request) return;
   request->window = window;
   request->directory = strdup(directory);
   request->drop = !!drop;
   types = request->directory ? eina_carray_iterator_new((void **)explore_clipboard_types) : NULL;
   if (!types)
     {
        explore_clipboard_request_free(NULL, request, NULL);
        return;
     }
   if (drop)
     future = efl_ui_dnd_drop_data_get(drop, seat, types);
   else
     future = efl_ui_selection_get(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, seat, types);
   if (!future)
     {
        explore_clipboard_request_free(NULL, request, NULL);
        return;
     }
   efl_future_then(window->win, future,
                   .data = request,
                   .success_type = EINA_VALUE_TYPE_CONTENT,
                   .success = explore_clipboard_received,
                   .error = explore_clipboard_error,
                   .free = explore_clipboard_request_free);
}

void
explore_clipboard_paste(Explore_Window *window, const char *directory)
{
   unsigned int seat = explore_clipboard_seat(window->win);

   if (window->clipboard_uri && explore_clipboard_x11_owner(window) == 0)
     explore_clipboard_reset(window);
   if (window->clipboard_uri)
     {
        explore_transfer_start(window, window->clipboard_uri, strlen(window->clipboard_uri),
                               directory, window->clipboard_cut, EINA_TRUE);
        return;
     }
   if (efl_ui_selection_has_selection(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, seat))
     explore_clipboard_request(window, directory, NULL, seat);
   else
     explore_status_set(window, "The clipboard is empty");
}

static void
explore_drag_visual_clear(Explore_Window *window)
{
   if (window->drag_visual) evas_object_del(window->drag_visual);
   window->drag_visual = NULL;
   window->drag_source = NULL;
   free(window->drag_pixels);
   window->drag_pixels = NULL;
}

void
explore_clipboard_close(Explore_Window *window)
{
   if (window->dragging)
     efl_ui_dnd_drag_cancel(window->win, window->drag_seat);
   free(window->native_drag_uri);
   window->native_drag_uri = NULL;
   explore_drag_visual_clear(window);
   if (window->drop_marker)
     {
        evas_object_del(window->drop_marker);
        window->drop_marker = NULL;
     }
   window->drop_target = NULL;
   explore_job_cancel(&window->transfer_job);
   explore_clipboard_reset(window);
}

static Elm_Object_Item *
explore_pane_item_at(Explore_Pane *pane, int x, int y)
{
   if (pane->window->view == EXPLORE_ICONS)
     return elm_gengrid_at_xy_item_get(pane->items, x, y, NULL, NULL);
   return elm_genlist_at_xy_item_get(pane->items, x, y, NULL);
}

const Explore_File *
explore_pane_file_at(Explore_Pane *pane, int x, int y)
{
   Elm_Object_Item *item = explore_pane_item_at(pane, x, y);

   return item ? elm_object_item_data_get(item) : NULL;
}

const Explore_File *
explore_pane_file_selected(Explore_Pane *pane)
{
   Elm_Object_Item *item;

   if (pane->window->view == EXPLORE_ICONS)
     item = elm_gengrid_selected_item_get(pane->items);
   else
     item = elm_genlist_selected_item_get(pane->items);
   return item ? elm_object_item_data_get(item) : NULL;
}

static void
explore_pane_transfer_key(void *data, Evas *canvas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane = data;
   Evas_Event_Key_Down *key = event;
   const Explore_File *file;

   if (pane->window->drag_source == pane && !strcmp(key->keyname, "Escape"))
     {
        explore_transfer_pane_unbind(pane);
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (key->event_flags & EVAS_EVENT_FLAG_ON_HOLD) return;
   if (!strcmp(key->keyname, "Delete"))
     {
        file = explore_pane_file_selected(pane);
        if (file) explore_delete_confirm(pane->window, file->path, &file->entry_info);
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (!evas_key_modifier_is_set(key->modifiers, "Control")) return;
   if (!strcasecmp(key->keyname, "v"))
     explore_clipboard_paste(pane->window, pane->path);
   else if (!strcasecmp(key->keyname, "c") || !strcasecmp(key->keyname, "x"))
     {
        file = explore_pane_file_selected(pane);
        if (file) explore_clipboard_copy(pane->window, file->path, !strcasecmp(key->keyname, "x"));
     }
   else return;
   key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
}

static const char *
explore_drop_directory(Explore_Window *window, Evas_Object *widget,
                        Eina_Position2D position, Elm_Object_Item **item)
{
   if (widget == window->places)
     {
        *item = elm_genlist_at_xy_item_get(widget, position.x, position.y, NULL);
        return explore_place_directory_get(*item);
     }

   Explore_Pane *pane = evas_object_data_get(widget, "explore_pane");
   const Explore_File *file;

   if (!pane) return NULL;
   *item = explore_pane_item_at(pane, position.x, position.y);
   file = *item ? elm_object_item_data_get(*item) : NULL;
   if (file && file->directory) return file->path;
   *item = NULL;
   return pane->path;
}

static void
explore_drop_hide(Explore_Window *window, Evas_Object *widget)
{
   if (window->drop_target != widget) return;
   if (window->drop_marker) evas_object_hide(window->drop_marker);
   window->drop_target = NULL;
}

static Eina_Bool
explore_drop_has_files(Eina_Accessor *types)
{
   unsigned int index;
   const char *type;

   if (!types) return EINA_FALSE;
   EINA_ACCESSOR_FOREACH(types, index, type)
     if (type && (!strcmp(type, "text/uri-list") ||
                  !strcmp(type, "x-special/gnome-copied-files") ||
                  !strcmp(type, "application/x-gnome-copied-files"))) return EINA_TRUE;
   return EINA_FALSE;
}

static void
explore_drop_show(Explore_Window *window, Evas_Object *widget, Eina_Position2D position)
{
   Elm_Object_Item *item = NULL;
   Eina_Rect view, area;

   if (!explore_drop_directory(window, widget, position, &item))
     {
        explore_drop_hide(window, widget);
        return;
     }
   view = efl_gfx_entity_geometry_get(widget);
   area = view;
   if (item)
     {
        Evas_Object *track = elm_object_item_track(item);

        if (track)
          {
             area = efl_gfx_entity_geometry_get(track);
             elm_object_item_untrack(item);
          }
     }
   if (!eina_rectangle_intersection(&area.rect, &view.rect))
     {
        explore_drop_hide(window, widget);
        return;
     }
   if (!window->drop_marker)
     {
        window->drop_marker = edje_object_add(evas_object_evas_get(widget));
        evas_object_layer_set(window->drop_marker, EVAS_LAYER_MAX - 1);
        evas_object_pass_events_set(window->drop_marker, EINA_TRUE);
     }
   const char *file, *group;

   edje_object_file_get(window->drop_marker, &file, &group);
   if ((!file || strcmp(file, window->theme)) &&
       !edje_object_file_set(window->drop_marker, window->theme, "explore/drop_indicator"))
     return;
   window->drop_target = widget;
   efl_gfx_entity_geometry_set(window->drop_marker, area);
   evas_object_show(window->drop_marker);
}

static void
explore_drop_position(void *data, const Efl_Event *event)
{
   Explore_Window *window = data;
   const Efl_Ui_Drop_Event *drop = event->info;

   if (explore_drop_has_files(drop->available_types))
     explore_drop_show(window, event->object, drop->position);
   else
     explore_drop_hide(window, event->object);
}

static void
explore_drop_left(void *data, const Efl_Event *event)
{
   explore_drop_hide(data, event->object);
}

static void
explore_drop_received(void *data, const Efl_Event *event)
{
   Explore_Window *window = data;
   const Efl_Ui_Drop_Dropped_Event *drop = event->info;
   Elm_Object_Item *item = NULL;
   const char *directory = explore_drop_directory(window, event->object, drop->dnd.position, &item);

   explore_drop_hide(window, event->object);
   if (drop->action && !strcmp(drop->action, "move")) return;
   if (!directory) return;
   if (window->native_drag_uri)
     explore_transfer_start(window, window->native_drag_uri, strlen(window->native_drag_uri),
                            directory, EINA_TRUE, EINA_FALSE);
   else
     explore_clipboard_request(window, directory, event->object, drop->dnd.seat);
}

void
explore_drop_target_bind(Explore_Window *window, Evas_Object *widget)
{
   efl_event_callback_add(widget, EFL_UI_DND_EVENT_DROP_ENTERED, explore_drop_position, window);
   efl_event_callback_add(widget, EFL_UI_DND_EVENT_DROP_POSITION_CHANGED, explore_drop_position, window);
   efl_event_callback_add(widget, EFL_UI_DND_EVENT_DROP_LEFT, explore_drop_left, window);
   efl_event_callback_add(widget, EFL_UI_DND_EVENT_DROP_DROPPED, explore_drop_received, window);
}

static void
explore_pane_drag_press(void *data, Evas *canvas EINA_UNUSED,
                        Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane = data;
   Evas_Event_Mouse_Down *mouse = event;
   const Explore_File *file;
   Elm_Object_Item *item;

   if (mouse->button != 1 || pane->window->dragging || pane->window->drag_visual) return;
   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_transfer_pane_unbind(pane);
   item = explore_pane_item_at(pane, mouse->canvas.x, mouse->canvas.y);
   file = item ? elm_object_item_data_get(item) : NULL;
   pane->drag_uri = file ? explore_file_uri_encode(file->path) : NULL;
   if (pane->drag_uri) efl_wref_add(item, &pane->drag_item);
   pane->drag_directory = file && file->directory;
   pane->drag_x = mouse->canvas.x;
   pane->drag_y = mouse->canvas.y;
   pane->drag_anchor_x = 0;
   pane->drag_anchor_y = 0;
   if (pane->drag_uri)
     {
        Eina_Bool tile = pane->window->view == EXPLORE_ICONS;
        Evas_Object *visual = tile ? elm_object_item_track(item) :
                                      elm_object_item_part_content_get(item, "elm.swallow.icon");

        if (visual)
          {
             Eina_Rect area = efl_gfx_entity_geometry_get(visual);

             pane->drag_anchor_x = pane->drag_x - area.x;
             pane->drag_anchor_y = pane->drag_y - area.y;
             if (tile) elm_object_item_untrack(item);
          }
     }
}

typedef struct
{
   Evas_Object *snapshot;
   unsigned int *pixels;
   int width, height;
} Explore_Drag_Snapshot;

static void
explore_drag_capture(void *data, Evas *canvas EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Drag_Snapshot *copy = data;
   int width, height, stride;
   unsigned int *pixels;

   if (copy->pixels) return;
   evas_object_image_size_get(copy->snapshot, &width, &height);
   if (width != copy->width || height != copy->height) return;
   pixels = evas_object_image_data_get(copy->snapshot, EINA_FALSE);
   if (!pixels) return;
   stride = evas_object_image_stride_get(copy->snapshot);
   size_t row = width * sizeof(*copy->pixels);

   if (stride >= (int)row)
     {
        copy->pixels = malloc(row * height);
        if (copy->pixels)
          for (int y = 0; y < height; y++)
            memcpy((unsigned char *)copy->pixels + row * y,
                   (const unsigned char *)pixels + (size_t)stride * y, row);
     }
   evas_object_image_data_set(copy->snapshot, pixels);
}

static unsigned int *
explore_drag_snapshot(Explore_Pane *pane, Elm_Object_Item *item, int *width, int *height)
{
   Evas *canvas = evas_object_evas_get(pane->items);
   Evas_Object *track = elm_object_item_track(item);
   int x, y, px, py, pw, ph;
   Explore_Drag_Snapshot copy = {0};

   if (!track) return NULL;
   evas_object_geometry_get(track, &x, &y, width, height);
   elm_object_item_untrack(item);
   evas_object_geometry_get(pane->items, &px, &py, &pw, &ph);
   if (*width <= 0 || *height <= 0 || *width > 2048 || *height > 2048 ||
       x < px || y < py || x + *width > px + pw || y + *height > py + ph) return NULL;
   copy.width = *width;
   copy.height = *height;
   copy.snapshot = evas_object_image_filled_add(canvas);
   if (!copy.snapshot) return NULL;
   evas_object_image_snapshot_set(copy.snapshot, EINA_TRUE);
   evas_object_pass_events_set(copy.snapshot, EINA_TRUE);
   evas_object_layer_set(copy.snapshot, EVAS_LAYER_MAX);
   evas_object_move(copy.snapshot, x, y);
   evas_object_resize(copy.snapshot, copy.width, copy.height);
   evas_object_show(copy.snapshot);
   evas_event_callback_add(canvas, EVAS_CALLBACK_RENDER_POST, explore_drag_capture, &copy);
   evas_render(canvas);
   evas_event_callback_del_full(canvas, EVAS_CALLBACK_RENDER_POST, explore_drag_capture, &copy);
   evas_object_del(copy.snapshot);
   return copy.pixels;
}

static Evas_Object *
explore_drag_icon(Explore_Window *window, Evas_Object *drag, Elm_Object_Item *item,
                  Eina_Bool directory, int *width, int *height)
{
   const char *file = NULL, *group = NULL;
   Evas_Object *source = item ? elm_object_item_part_content_get(item, "elm.swallow.icon") : NULL;

   if (source)
     {
        elm_image_file_get(source, &file, &group);
        evas_object_geometry_get(source, NULL, NULL, width, height);
     }
   if (file)
     {
        Evas_Object *image = elm_image_add(drag);

        if (elm_image_file_set(image, file, group)) return image;
        evas_object_del(image);
     }
   return explore_icon_add(window, drag, directory ? "folder" : "file");
}

static Evas_Object *
explore_drag_tile(Explore_Pane *pane, Evas_Object *drag, Elm_Object_Item *item)
{
   Explore_Window *window = pane->window;
   const Explore_File *file = elm_object_item_data_get(item);
   const char *group = window->settings.theme ? "elm/gengrid/item/explore/default" :
                                                "elm/gengrid/item/default/default";
   const char *theme = window->settings.theme ? window->theme :
                       elm_theme_group_path_find(elm_object_theme_get(pane->items), group);
   Evas_Object *tile = elm_layout_add(drag);
   Evas_Object *image;
   int width = 0, height = 0;
   char *name;

   if (!theme || !elm_layout_file_set(tile, theme, group))
     {
        evas_object_del(tile);
        return NULL;
     }
   name = elm_entry_utf8_to_markup(file->name);
   elm_layout_text_set(tile, "elm.text", name);
   free(name);
   image = explore_drag_icon(window, tile, item, file->directory, &width, &height);
   elm_layout_content_set(tile, "elm.swallow.icon", image);
   evas_object_show(image);
   if (elm_gengrid_item_selected_get(item))
     elm_layout_signal_emit(tile, "elm,state,selected", "elm");
   return tile;
}

static Evas_Object *
explore_drag_visual_add(Explore_Pane *pane, Evas_Object *parent)
{
   Explore_Window *window = pane->window;
   Elm_Object_Item *item = pane->drag_item;
   Evas_Object *visual = NULL;
   int width = window->drag_width, height = window->drag_height;

   if (window->drag_pixels)
     {
        visual = evas_object_image_filled_add(evas_object_evas_get(parent));
        if (visual)
          {
             evas_object_image_size_set(visual, width, height);
             evas_object_image_data_copy_set(visual, window->drag_pixels);
          }
     }
   else if (window->view == EXPLORE_ICONS && item)
     visual = explore_drag_tile(pane, parent, item);
   if (!visual)
     visual = explore_drag_icon(window, parent, item, pane->drag_directory, &width, &height);
   if (!visual) return NULL;
   if (width <= 0 || height <= 0)
     width = height = ELM_SCALE_SIZE(34);

   window->drag_width = width;
   window->drag_height = height;
   Eina_Size2D size = EINA_SIZE2D(width, height);
   evas_object_size_hint_weight_set(visual, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(visual, EVAS_HINT_FILL, EVAS_HINT_FILL);
   efl_gfx_hint_size_min_set(visual, size);
   efl_gfx_entity_size_set(visual, size);
   evas_object_pass_events_set(visual, EINA_TRUE);
   if (efl_isa(visual, EFL_UI_WIDGET_CLASS)) elm_object_focus_allow_set(visual, EINA_FALSE);
   return visual;
}

static Eina_Position2D
explore_drag_offset(const Explore_Pane *pane)
{
   const Explore_Window *window = pane->window;

   return EINA_POSITION2D(-MIN(MAX(pane->drag_anchor_x, 0), window->drag_width - 1),
                         -MIN(MAX(pane->drag_anchor_y, 0), window->drag_height - 1));
}

static Evas_Object *
explore_drag_target_at(Explore_Window *window, Eina_Position2D position)
{
   Evas_Object *targets[] = {
      window->places, window->panes[0].items,
      window->view == EXPLORE_SPLIT ? window->panes[1].items : NULL
   };

   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(targets); i++)
     {
        Evas_Object *target = targets[i];

        if (!target || !evas_object_visible_get(target)) continue;
        Eina_Rect area = efl_gfx_entity_geometry_get(target);

        if (eina_rectangle_coords_inside(&area.rect, position.x, position.y)) return target;
     }
   return NULL;
}

static Eina_Bool
explore_drag_promote(Explore_Pane *pane)
{
   Explore_Window *window = pane->window;
   Eina_Position2D offset = explore_drag_offset(pane);
   unsigned int seat = explore_clipboard_seat(window->win);
   Eina_Content *content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL(pane->drag_uri),
                                             "text/uri-list");
   Efl_Content *drag;
   Evas_Object *visual;

   if (!content) return EINA_FALSE;
   drag = efl_ui_dnd_drag_start(window->win, content, "copy", seat);
   if (!drag) return EINA_FALSE;
   visual = explore_drag_visual_add(pane, drag);
   if (visual)
     {
        Eina_Size2D size = EINA_SIZE2D(window->drag_width, window->drag_height);

        efl_content_set(drag, visual);
        efl_gfx_hint_size_min_set(drag, size);
        efl_gfx_entity_size_set(drag, size);
        efl_ui_dnd_drag_offset_set(window->win, seat, EINA_SIZE2D(offset.x, offset.y));
        evas_object_show(visual);
     }
   window->drag_seat = seat;
   window->dragging = EINA_TRUE;
   free(window->native_drag_uri);
   window->native_drag_uri = pane->drag_uri;
   pane->drag_uri = NULL;
   explore_drag_visual_clear(window);
   explore_drop_hide(window, window->drop_target);
   return EINA_TRUE;
}

static void
explore_pane_drag_move(void *data, Evas *canvas EINA_UNUSED,
                       Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane = data;
   Explore_Window *window = pane->window;
   Evas_Event_Mouse_Move *mouse = event;
   Eina_Position2D position = EINA_POSITION2D(mouse->cur.canvas.x, mouse->cur.canvas.y);
   Evas_Object *target;

   if (!pane->drag_uri || window->dragging || !(mouse->buttons & 1)) return;
   if (!window->drag_visual)
     {
        if (abs(position.x - pane->drag_x) < ELM_SCALE_SIZE(8) &&
            abs(position.y - pane->drag_y) < ELM_SCALE_SIZE(8)) return;

        window->drag_width = ELM_SCALE_SIZE(34);
        window->drag_height = window->drag_width;
        if (window->view == EXPLORE_ICONS && pane->drag_item)
          window->drag_pixels = explore_drag_snapshot(pane, pane->drag_item,
                                                       &window->drag_width, &window->drag_height);
        window->drag_visual = explore_drag_visual_add(pane, window->win);
        if (!window->drag_visual)
          {
             explore_drag_visual_clear(window);
             return;
          }
        window->drag_source = pane;
        evas_object_layer_set(window->drag_visual, EVAS_LAYER_MAX);
        evas_object_show(window->drag_visual);
     }

   mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   Eina_Rect bounds = efl_gfx_entity_geometry_get(window->layout);
   if (!eina_rectangle_coords_inside(&bounds.rect, position.x, position.y) &&
       explore_drag_promote(pane)) return;

   Eina_Position2D offset = explore_drag_offset(pane);
   evas_object_move(window->drag_visual, position.x + offset.x, position.y + offset.y);
   target = explore_drag_target_at(window, position);
   if (target != window->drop_target) explore_drop_hide(window, window->drop_target);
   if (target) explore_drop_show(window, target, position);
}

static void
explore_pane_drag_release(void *data, Evas *canvas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane = data;
   Explore_Window *window = pane->window;
   Evas_Event_Mouse_Up *mouse = event;

   if (mouse->button != 1) return;
   if (window->drag_source == pane && pane->drag_uri)
     {
        Eina_Position2D position = EINA_POSITION2D(mouse->canvas.x, mouse->canvas.y);
        Evas_Object *target = explore_drag_target_at(window, position);
        Elm_Object_Item *item = NULL;
        const char *directory = target ? explore_drop_directory(window, target, position, &item) : NULL;

        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        explore_drag_visual_clear(window);
        explore_drop_hide(window, window->drop_target);
        if (directory)
          explore_transfer_start(window, pane->drag_uri, strlen(pane->drag_uri),
                                 directory, EINA_TRUE, EINA_FALSE);
     }
   explore_transfer_pane_unbind(pane);
}

void
explore_transfer_pane_bind(Explore_Pane *pane)
{
   Evas_Object *items = pane->items;

   evas_object_event_callback_add(items, EVAS_CALLBACK_KEY_DOWN, explore_pane_transfer_key, pane);
   evas_object_event_callback_add(items, EVAS_CALLBACK_MOUSE_DOWN, explore_pane_drag_press, pane);
   evas_object_event_callback_add(items, EVAS_CALLBACK_MOUSE_MOVE, explore_pane_drag_move, pane);
   evas_object_event_callback_add(items, EVAS_CALLBACK_MOUSE_UP, explore_pane_drag_release, pane);
   explore_drop_target_bind(pane->window, items);

}

void
explore_transfer_pane_unbind(Explore_Pane *pane)
{
   if (pane->window->drag_source == pane)
     {
        explore_drag_visual_clear(pane->window);
        explore_drop_hide(pane->window, pane->window->drop_target);
     }
   if (pane->items) explore_drop_hide(pane->window, pane->items);
   if (pane->drag_item) efl_wref_del(pane->drag_item, &pane->drag_item);
   free(pane->drag_uri);
   pane->drag_uri = NULL;
}
