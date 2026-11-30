#define _GNU_SOURCE
#define EFL_BETA_API_SUPPORT
#include <Efl_Ui.h>

#include "explore_clipboard.h"
#include "explore_config.h"
#if EXPLORE_HAVE_ECORE_X
#include <Ecore_X.h>
#include <Ecore_Input.h>
#endif
#include "explore_transfer.h"
#include "explore_places.h"
#include "explore_delete.h"
#include "explore_transfers.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "explore_i18n.h"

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
   Evas_Device *seat;

   seat = evas_default_device_get(evas_object_evas_get(obj), EVAS_DEVICE_CLASS_SEAT);

   return seat ? evas_device_seat_id_get(seat) : 0;
}

/* EFL's X11 backend can report ownership changes without a widget owner. */
static int
explore_clipboard_x11_owner(Explore_Window *window EINA_UNUSED)
{
#if EXPLORE_HAVE_ECORE_X
   Ecore_X_Window native;

   native = elm_win_xwindow_get(window->win);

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
   window->clipboard_source = NULL;
   window->clipboard_generation++;
}

static void
explore_clipboard_changed(void *data, const Efl_Event *event)
{
   Explore_Window *window;
   Explore_Window *service;
   const Efl_Ui_Wm_Selection_Changed *change;

   window = data;
   service = explore_service_window(window);
   change = event->info;

   if (service->clipboard_source == window && change->buffer == EFL_UI_CNP_BUFFER_COPY_AND_PASTE &&
       change->caused_by != window->win && explore_clipboard_x11_owner(window) != 1)
     explore_clipboard_reset(service);
}

static void
explore_drag_refresh_window(Explore_Window *window)
{
   Explore_Pane *pane;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     {
        pane = &window->panes[i];
        if (pane->dirty && !pane->load) explore_pane_refresh(pane);
     }
}

static void
explore_drag_refresh_pending(Explore_Window *window)
{
   const Eina_List *node;
   Explore_Window *browser;

   if (!window->service) explore_drag_refresh_window(window);
   EINA_LIST_FOREACH(explore_application_windows(window), node, browser)
     explore_drag_refresh_window(browser);
}

static void
explore_drag_scroll_stop(Explore_Window *window)
{
   if (window->drag_scroll_timer) ecore_timer_del(window->drag_scroll_timer);
   window->drag_scroll_timer = NULL;
   window->drag_scroll_target = NULL;
}

static void explore_drag_clear(Explore_Window *window);
static void explore_pane_rectangle_finish(Explore_Pane *pane, Eina_Bool revert);
static int explore_drag_scroll_step(Evas_Object *target, Eina_Position2D position);
static Eina_Bool explore_drag_scroll_by(Evas_Object *target, int step);
static void explore_drop_hide(Explore_Window *window, Evas_Object *widget);

static Eina_Bool
explore_drag_is_local(Explore_Window *window)
{
#if EXPLORE_HAVE_ECORE_X
   Ecore_X_Window source;

   source = elm_win_xwindow_get(window->win);

   if (source)
     return ecore_x_selection_owner_get(ECORE_X_ATOM_SELECTION_XDND) == source;
#endif
   return window->dragging;
}

static void
explore_pane_drag_done(void *data, const Efl_Event *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Pane *source;

   window = data;
   source = window->drag_source;
   window->dragging = EINA_FALSE;
   explore_drag_clear(window);
   explore_drop_hide(window, window->drop_target);
   if (source) explore_transfer_pane_unbind(source);
   /* X11 delivers the drop to our target after notifying the source. */
   if (!explore_drag_is_local(window))
     {
        free(window->native_drag_uri);
        window->native_drag_uri = NULL;
     }
   explore_drag_refresh_pending(window);
}

static void
explore_drag_cancel_native(Explore_Window *window)
{
#if EXPLORE_HAVE_ECORE_X
   Ecore_X_Window source;

   source = elm_win_xwindow_get(window->win);

   /* EFL releases its X11 grab through the drop path. Reject the drop first. */
   if (source) ecore_x_dnd_abort(source);
#endif
   free(window->native_drag_uri);
   window->native_drag_uri = NULL;
   efl_ui_dnd_drag_cancel(window->win, window->drag_seat);
}

#if EXPLORE_HAVE_ECORE_X
static Eina_Bool
explore_drag_x11_key(void *data, int type EINA_UNUSED, void *event)
{
   Explore_Window *window;
   const Ecore_Event_Key *key;

   window = data;
   key = event;
   if (!window->dragging || strcmp(key->keyname, "Escape")) return ECORE_CALLBACK_PASS_ON;
   explore_drag_cancel_native(window);
   return ECORE_CALLBACK_DONE;
}
#endif

static void
explore_drag_key_down(void *data, Evas *canvas EINA_UNUSED,
                      Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Window *window;
   Evas_Event_Key_Down *key;

   window = data;
   key = event;
   if (!window->drag_source || strcmp(key->keyname, "Escape")) return;

   key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   if (window->dragging) explore_drag_cancel_native(window);
   else explore_transfer_pane_unbind(window->drag_source);
}

void
explore_clipboard_bind(Explore_Window *window)
{
   efl_event_callback_add(window->win, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED,
                          explore_clipboard_changed, window);
   efl_event_callback_add(window->win, EFL_UI_DND_EVENT_DRAG_FINISHED,
                          explore_pane_drag_done, window);
   evas_object_event_callback_add(window->win, EVAS_CALLBACK_KEY_DOWN,
                                  explore_drag_key_down, window);
}

static char *
explore_pane_selection_uri(Explore_Pane *pane, const char *path)
{
   const Eina_List *items, *node;
   Elm_Object_Item *item;
   Eina_Strbuf *buffer;

   items = explore_pane_selected_items(pane, path);
   if (!items) return path ? explore_file_uri_encode(path) : NULL;
   buffer = eina_strbuf_new();
   if (!buffer) return NULL;
   EINA_LIST_FOREACH(items, node, item)
     {
        const Explore_File *file;
        char *uri;
        Eina_Bool appended;

        file = elm_object_item_data_get(item);
        uri = explore_file_uri_encode(file->path);
        appended = uri && eina_strbuf_append(buffer, uri);
        free(uri);
        if (!appended)
          {
             eina_strbuf_free(buffer);
             return NULL;
          }
     }
   return eina_strbuf_release(buffer);
}

static void
explore_clipboard_publish(Explore_Window *window, char *uri, Eina_Bool cut)
{
   Eina_Content *content;
   Explore_Window *service;

   service = explore_service_window(window);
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
   explore_clipboard_reset(service);
   efl_ui_selection_set(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, content,
                         explore_clipboard_seat(window->win));
   service->clipboard_source = window;
   service->clipboard_uri = uri;
   service->clipboard_cut = cut;
   explore_status_set(window, cut ? _("Cut to clipboard") : _("Copied to clipboard"));
}

void
explore_clipboard_copy(Explore_Pane *pane, const char *path, Eina_Bool cut)
{
   explore_clipboard_publish(pane->window, explore_pane_selection_uri(pane, path), cut);
}

void
explore_clipboard_transfer_finished(Explore_Window *window, const Explore_Transfer *transfer)
{
   Explore_Window *source_window;
   Eina_Strbuf *remaining;
   const Eina_List *node;
   const Explore_Transfer_Source *source;
   char *uri;
   Eina_Bool appended;

   source_window = window->clipboard_source;
   if (!source_window || !transfer->move || !window->clipboard_cut ||
       window->clipboard_generation != transfer->clipboard_generation ||
       !transfer->completed) return;
   if (explore_clipboard_x11_owner(source_window) == 0)
     {
        explore_clipboard_reset(window);
        return;
     }
   remaining = eina_strbuf_new();
   if (!remaining) return;
   EINA_LIST_FOREACH(transfer->sources, node, source)
     {
        if (source->completed) continue;
        uri = explore_file_uri_encode(source->path);
        appended = uri && eina_strbuf_append(remaining, uri);
        free(uri);
        if (!appended) break;
     }
   explore_clipboard_reset(window);
   efl_ui_selection_clear(source_window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE,
                          explore_clipboard_seat(source_window->win));
   if (!node && eina_strbuf_length_get(remaining))
     explore_clipboard_publish(source_window, eina_strbuf_release(remaining), EINA_TRUE);
   else eina_strbuf_free(remaining);
}

static Eina_Value
explore_clipboard_received(Eo *obj EINA_UNUSED, void *data, const Eina_Value value)
{
   Explore_Clipboard_Request *request;
   Explore_Window *window;
   Eina_Content *content;
   Eina_Slice bytes;
   const char *uri;
   size_t length;
   Eina_Bool move;

   request = data;
   window = request->window;
   if (!window->win) return EINA_VALUE_EMPTY;
   content = eina_value_to_content(&value);
   bytes = eina_content_data_get(content);
   uri = bytes.mem;
   length = bytes.len;
   move = EINA_FALSE;

   if (!uri || !length)
     {
        explore_status_set(window, _("The selection has no local files"));
        return EINA_VALUE_EMPTY;
     }
   while (length && !uri[length - 1]) length--;
   if (!request->drop)
     {
        const char *type;

        type = eina_content_type_get(content);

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
             const char *line, *end;
             size_t comment, marker;

             line = uri;
             end = memchr(uri, '\n', length);
             comment = sizeof(explore_clipboard_x11_comment) - 1;
             marker = sizeof(explore_clipboard_cut_marker) - 1;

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
   explore_transfers_enqueue(window, uri, length, request->directory, move, EINA_FALSE);
   return EINA_VALUE_EMPTY;
}

static Eina_Value
explore_clipboard_error(Eo *obj EINA_UNUSED, void *data, Eina_Error error)
{
   Explore_Clipboard_Request *request;

   request = data;

   if (error != ECANCELED && request->window->win)
     explore_status_set(request->window, _("The selection has no local files"));
   return EINA_VALUE_EMPTY;
}

static void
explore_clipboard_request_free(Eo *obj EINA_UNUSED, void *data,
                               const Eina_Future *future EINA_UNUSED)
{
   Explore_Clipboard_Request *request;

   request = data;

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

Eina_Bool
explore_clipboard_has_selection(Explore_Window *window)
{
   Explore_Window *service;

   service = explore_service_window(window);
   if (service->clipboard_source && explore_clipboard_x11_owner(service->clipboard_source) != 0)
     return EINA_TRUE;
   return efl_ui_selection_has_selection(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE,
                                         explore_clipboard_seat(window->win));
}

void
explore_clipboard_paste(Explore_Window *window, const char *directory)
{
   unsigned int seat;

   Explore_Window *service;

   service = explore_service_window(window);
   seat = explore_clipboard_seat(window->win);

   if (!directory || !strcmp(directory, EXPLORE_TRASH_PATH)) return;
   if (service->clipboard_source && explore_clipboard_x11_owner(service->clipboard_source) == 0)
     explore_clipboard_reset(service);
   if (service->clipboard_uri)
     {
        explore_transfers_enqueue(window, service->clipboard_uri, strlen(service->clipboard_uri),
                                  directory, service->clipboard_cut, EINA_TRUE);
        return;
     }
   if (efl_ui_selection_has_selection(window->win, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, seat))
     explore_clipboard_request(window, directory, NULL, seat);
   else
     explore_status_set(window, _("The clipboard is empty"));
}

static void
explore_drag_clear(Explore_Window *window)
{
   explore_drag_scroll_stop(window);
#if EXPLORE_HAVE_ECORE_X
   if (window->drag_keyboard_handler)
     {
        ecore_event_handler_del(window->drag_keyboard_handler);
        window->drag_keyboard_handler = NULL;
        ecore_x_keyboard_ungrab();
     }
#endif
   if (window->drag_source)
     {
        if (window->drag_escape_grabbed)
          evas_object_key_ungrab(window->win, "Escape", 0, 0);
        window->drag_escape_grabbed = EINA_FALSE;
        elm_object_scroll_freeze_pop(window->drag_source->items);
     }
   if (window->drag_visual) evas_object_del(window->drag_visual);
   window->drag_visual = NULL;
   window->drag_source = NULL;
   free(window->drag_pixels);
   window->drag_pixels = NULL;
}

void
explore_clipboard_close(Explore_Window *window)
{
   Explore_Window *service;

   service = explore_service_window(window);
   if (window->dragging) explore_drag_cancel_native(window);
   if (window->active) explore_pane_rectangle_finish(window->active, EINA_FALSE);
   free(window->native_drag_uri);
   window->native_drag_uri = NULL;
   explore_drag_clear(window);
   if (window->drop_marker)
     {
        evas_object_del(window->drop_marker);
        window->drop_marker = NULL;
     }
   window->drop_target = NULL;
   if (service->clipboard_source == window)
     {
        const Eina_List *node;
        Explore_Window *browser;
        unsigned int generation;

        generation = service->clipboard_generation;
        if (explore_clipboard_x11_owner(window) != 0)
          EINA_LIST_FOREACH(explore_application_windows(window), node, browser)
            if (browser != window && browser->win)
              {
                 explore_clipboard_publish(browser, strdup(service->clipboard_uri),
                                           service->clipboard_cut);
                 if (service->clipboard_source == browser)
                   {
                      service->clipboard_generation = generation;
                      return;
                   }
                 break;
              }
        explore_clipboard_reset(service);
     }
}

static Eina_Bool
explore_pane_icon_bounds(Explore_Pane *pane, Elm_Object_Item *item, Eina_Rect *area)
{
   Evas_Object *track;
   int gutter;

   track = elm_object_item_track(item);
   if (!track) return EINA_FALSE;
   *area = efl_gfx_entity_geometry_get(track);
   elm_object_item_untrack(item);

   gutter = pane->icon_gutter;
   area->x += gutter;
   area->y += gutter;
   area->w -= 2 * gutter;
   area->h -= 2 * gutter;
   return area->w > 0 && area->h > 0;
}

static Elm_Object_Item *
explore_pane_item_at(Explore_Pane *pane, int x, int y)
{
   Elm_Object_Item *item;
   Eina_Rect area;

   if (!pane->items_grid) return elm_genlist_at_xy_item_get(pane->items, x, y, NULL);

   item = elm_gengrid_at_xy_item_get(pane->items, x, y, NULL, NULL);
   if (item && explore_pane_icon_bounds(pane, item, &area) &&
       eina_rectangle_coords_inside(&area.rect, x, y)) return item;
   return NULL;
}

const Explore_File *
explore_pane_file_at(Explore_Pane *pane, int x, int y)
{
   Elm_Object_Item *item;

   item = explore_pane_item_at(pane, x, y);

   return item ? elm_object_item_data_get(item) : NULL;
}

const Eina_List *
explore_pane_selected_items(Explore_Pane *pane, const char *path)
{
   const Eina_List *items, *node;
   Elm_Object_Item *item;
   const Explore_File *file;

   items = pane->items_grid ? elm_gengrid_selected_items_get(pane->items) :
                              elm_genlist_selected_items_get(pane->items);
   if (!path) return items;
   EINA_LIST_FOREACH(items, node, item)
     {
        file = elm_object_item_data_get(item);
        if (!strcmp(path, file->path)) return items;
     }
   return NULL;
}

static void
explore_pane_icon_selection_clear(Explore_Pane *pane)
{
   const Eina_List *selected;

   while ((selected = elm_gengrid_selected_items_get(pane->items)))
     elm_gengrid_item_selected_set(eina_list_data_get(selected), EINA_FALSE);
}

static void
explore_pane_rectangle_finish(Explore_Pane *pane, Eina_Bool revert)
{
   Elm_Object_Item *item;
   const Eina_List *node;

   pane->selection_pending = EINA_FALSE;
   if (pane->selection_scroll_timer)
     {
        ecore_timer_del(pane->selection_scroll_timer);
        pane->selection_scroll_timer = NULL;
     }
   if (!pane->selection_outline) return;
   if (revert)
     {
        pane->restoring_selection = EINA_TRUE;
        explore_pane_icon_selection_clear(pane);
        EINA_LIST_FOREACH(pane->selection_before, node, item)
          elm_gengrid_item_selected_set(item, EINA_TRUE);
        pane->restoring_selection = EINA_FALSE;
     }
   eina_list_free(pane->selection_before);
   pane->selection_before = NULL;
   evas_object_del(pane->selection_outline);
   pane->selection_outline = NULL;
   elm_object_scroll_freeze_pop(pane->items);
}

static Eina_Bool
explore_pane_rectangle_start(Explore_Pane *pane)
{
   const Eina_List *selected;
   Evas_Object *outline;

   outline = edje_object_add(evas_object_evas_get(pane->items));
   if (!outline || !edje_object_file_set(outline, pane->window->theme, "explore/selection_marquee"))
     {
        if (outline) evas_object_del(outline);
        return EINA_FALSE;
     }
   selected = elm_gengrid_selected_items_get(pane->items);
   pane->selection_before = eina_list_clone(selected);
   if (selected && !pane->selection_before)
     {
        evas_object_del(outline);
        return EINA_FALSE;
     }
   pane->selection_outline = outline;
   pane->selection_cells = EINA_RECT(0, 0, 0, 0);
   pane->selection_item_count = 0;
   evas_object_layer_set(outline, EVAS_LAYER_MAX - 1);
   evas_object_pass_events_set(outline, EINA_TRUE);
   evas_object_show(outline);
   elm_object_scroll_freeze_push(pane->items);
   explore_pane_icon_selection_clear(pane);
   return EINA_TRUE;
}

static void
explore_rectangle_cell_range(int start, int end, int size, int gutter, int *first, int *count)
{
   int last;

   *first = start > 0 ? (start + gutter) / size : 0;
   last = end < gutter ? -1 : (end - gutter) / size;
   *count = last >= *first ? last - *first + 1 : 0;
}

static void
explore_pane_rectangle_select(Explore_Pane *pane, Eina_Rect area)
{
   Evas_Object *grid;
   Eina_List *realized;
   Elm_Object_Item *item;
   Eina_Rect tile, cells;
   unsigned int col, row, item_count;
   int width, height, x, y, left, right;

   grid = pane->items;
   realized = elm_gengrid_realized_items_get(grid);
   item = eina_list_data_get(realized);
   eina_list_free(realized);
   if (!item || !explore_pane_icon_bounds(pane, item, &tile)) return;
   elm_gengrid_item_size_get(grid, &width, &height);
   if (width <= 0 || height <= 0) return;
   elm_gengrid_item_pos_get(item, &col, &row);

   /* Map the content rectangle to grid cells, including rows outside the viewport. */
   if (elm_object_mirrored_get(grid))
     {
        x = tile.x + tile.w + pane->icon_gutter + (int)col * width;
        left = x - area.x - area.w;
        right = x - area.x - 1;
     }
   else
     {
        x = tile.x - pane->icon_gutter - (int)col * width;
        left = area.x - x;
        right = left + area.w - 1;
     }
   y = tile.y - pane->icon_gutter - (int)row * height;
   explore_rectangle_cell_range(left, right, width, pane->icon_gutter, &cells.x, &cells.w);
   explore_rectangle_cell_range(area.y - y, area.y - y + area.h - 1,
                                height, pane->icon_gutter, &cells.y, &cells.h);

   item_count = elm_gengrid_items_count(grid);
   if (item_count == pane->selection_item_count &&
       eina_rectangle_equal(&cells.rect, &pane->selection_cells.rect)) return;
   pane->selection_cells = cells;
   pane->selection_item_count = item_count;

   pane->restoring_selection = EINA_TRUE;
   for (item = elm_gengrid_first_item_get(grid); item; item = elm_gengrid_item_next_get(item))
     {
        elm_gengrid_item_pos_get(item, &col, &row);
        elm_gengrid_item_selected_set(item, eina_rectangle_coords_inside(&cells.rect, col, row));
     }
   pane->restoring_selection = EINA_FALSE;
}

static void
explore_pane_rectangle_update(Explore_Pane *pane)
{
   Eina_Rect area, view, visible;
   int x, y, anchor_x, anchor_y;
   Eina_Position2D position;

   position = pane->selection_pointer;
   view = efl_gfx_entity_geometry_get(pane->items);
   if (view.w <= 0 || view.h <= 0) return;
   if (position.x < view.x) position.x = view.x;
   if (position.x >= view.x + view.w) position.x = view.x + view.w - 1;
   if (position.y < view.y) position.y = view.y;
   if (position.y >= view.y + view.h) position.y = view.y + view.h - 1;

   elm_scroller_region_get(pane->items, &x, &y, NULL, NULL);
   anchor_x = pane->drag_x + pane->selection_scroll_origin.x - x;
   anchor_y = pane->drag_y + pane->selection_scroll_origin.y - y;
   area.x = position.x < anchor_x ? position.x : anchor_x;
   area.y = position.y < anchor_y ? position.y : anchor_y;
   area.w = abs(position.x - anchor_x) + 1;
   area.h = abs(position.y - anchor_y) + 1;
   visible = area;
   if (eina_rectangle_intersection(&visible.rect, &view.rect))
     efl_gfx_entity_geometry_set(pane->selection_outline, visible);
   explore_pane_rectangle_select(pane, area);
}

static Eina_Bool
explore_pane_rectangle_scroll(void *data)
{
   Explore_Pane *pane;
   int step;

   pane = data;
   step = explore_drag_scroll_step(pane->items, pane->selection_pointer);
   if (explore_drag_scroll_by(pane->items, step)) explore_pane_rectangle_update(pane);
   return ECORE_CALLBACK_RENEW;
}

static void
explore_pane_rectangle_move(Explore_Pane *pane, Eina_Position2D position)
{
   if (!pane->selection_outline)
     {
        if (abs(position.x - pane->drag_x) < ELM_SCALE_SIZE(4) &&
            abs(position.y - pane->drag_y) < ELM_SCALE_SIZE(4)) return;
        if (!explore_pane_rectangle_start(pane)) return;
     }

   pane->selection_pointer = position;
   explore_pane_rectangle_update(pane);
   if (explore_drag_scroll_step(pane->items, position))
     {
        if (!pane->selection_scroll_timer)
          pane->selection_scroll_timer = ecore_timer_add(1.0 / 60.0, explore_pane_rectangle_scroll, pane);
     }
   else if (pane->selection_scroll_timer)
     {
        ecore_timer_del(pane->selection_scroll_timer);
        pane->selection_scroll_timer = NULL;
     }
}

static void
explore_pane_transfer_key(void *data, Evas *canvas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane;
   Evas_Event_Key_Down *key;
   Eina_Bool control, shift, trash;
   const Eina_List *selected;
   const Explore_File *file;

   pane = data;
   key = event;
   if (pane->selection_pending && !strcmp(key->keyname, "Escape"))
     {
        explore_pane_rectangle_finish(pane, EINA_TRUE);
        if (pane->dirty && !pane->load) explore_pane_refresh(pane);
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (pane->window->drag_source == pane && !strcmp(key->keyname, "Escape"))
     {
        if (pane->window->dragging) explore_drag_cancel_native(pane->window);
        else explore_transfer_pane_unbind(pane);
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (key->event_flags & EVAS_EVENT_FLAG_ON_HOLD) return;
   control = evas_key_modifier_is_set(key->modifiers, "Control");
   shift = evas_key_modifier_is_set(key->modifiers, "Shift");
   trash = pane->path && !strcmp(pane->path, EXPLORE_TRASH_PATH);
   if (!strcmp(key->keyname, "Delete"))
     {
        if (trash) explore_delete_confirm(pane, NULL, NULL, EXPLORE_FILE_TRASH_DELETE);
        else if (!shift) explore_delete_confirm(pane, NULL, NULL, EXPLORE_FILE_TRASH);
     }
   else if (control && !strcasecmp(key->keyname, "a"))
     explore_pane_select_all(pane);
   else if (trash) return;
   else if (!strcmp(key->keyname, "F2"))
     {
        selected = explore_pane_selected_items(pane, NULL);
        if (eina_list_count(selected) != 1)
          explore_status_set(pane->window, _("Select one item to rename"));
        else
          {
             file = elm_object_item_data_get(eina_list_data_get(selected));
             explore_pane_name_dialog(pane, file->path, &file->entry_info);
          }
     }
   else if (control && shift && !strcasecmp(key->keyname, "n"))
     explore_pane_name_dialog(pane, NULL, NULL);
   else if (control && !strcasecmp(key->keyname, "v"))
     explore_clipboard_paste(pane->window, pane->path);
   else if (control && (!strcasecmp(key->keyname, "c") || !strcasecmp(key->keyname, "x")))
     explore_clipboard_copy(pane, NULL, !strcasecmp(key->keyname, "x"));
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
        const char *path;

        path = explore_place_directory_get(*item);
        return path && strcmp(path, EXPLORE_TRASH_PATH) ? path : NULL;
     }

   Explore_Pane *pane;
   const Explore_File *file;

   pane = evas_object_data_get(widget, "explore_pane");

   if (!pane || !pane->path || !strcmp(pane->path, EXPLORE_TRASH_PATH)) return NULL;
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
   Elm_Object_Item *item;
   Eina_Rect view, area;

   item = NULL;

   if (!explore_drop_directory(window, widget, position, &item))
     {
        explore_drop_hide(window, widget);
        return;
     }
   view = efl_gfx_entity_geometry_get(widget);
   area = view;
   if (item)
     {
        Evas_Object *track;

        track = elm_object_item_track(item);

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

static int
explore_drag_scroll_step(Evas_Object *target, Eina_Position2D position)
{
   Eina_Rect area;
   int edge, distance;

   area = efl_gfx_entity_geometry_get(target);
   edge = ELM_SCALE_SIZE(40);
   if (edge > area.h / 2) edge = area.h / 2;
   if (!edge || !eina_rectangle_coords_inside(&area.rect, position.x, position.y))
     return 0;
   distance = position.y - area.y;
   if (distance < edge)
     return -ELM_SCALE_SIZE(2) - ELM_SCALE_SIZE(14) * (edge - distance) / edge;
   distance = area.y + area.h - 1 - position.y;
   if (distance < edge)
     return ELM_SCALE_SIZE(2) + ELM_SCALE_SIZE(14) * (edge - distance) / edge;
   return 0;
}

static Eina_Bool
explore_drag_scroll_by(Evas_Object *target, int step)
{
   int x, y, width, height, content_height, next;

   if (!step) return EINA_FALSE;
   elm_scroller_region_get(target, &x, &y, &width, &height);
   elm_scroller_child_size_get(target, NULL, &content_height);
   next = y + step;
   if (next > content_height - height) next = content_height - height;
   if (next < 0) next = 0;
   if (next == y) return EINA_FALSE;
   elm_scroller_region_show(target, x, next, width, height);
   evas_smart_objects_calculate(evas_object_evas_get(target));
   return EINA_TRUE;
}

static Eina_Bool
explore_drag_scroll_tick(void *data)
{
   Explore_Window *window;
   Evas_Object *target;
   Eina_Position2D position;
   int step;

   window = data;
   target = window->drag_scroll_target;
   position = window->drag_scroll_position;
   step = explore_drag_scroll_step(target, position);
   if (explore_drag_scroll_by(target, step)) explore_drop_show(window, target, position);
   return ECORE_CALLBACK_RENEW;
}

static void
explore_drag_target_update(Explore_Window *window, Evas_Object *target,
                           Eina_Position2D position)
{
   if (target != window->drop_target) explore_drop_hide(window, window->drop_target);
   if (target) explore_drop_show(window, target, position);

   if (!target || !explore_drag_scroll_step(target, position))
     {
        explore_drag_scroll_stop(window);
        return;
     }
   window->drag_scroll_target = target;
   window->drag_scroll_position = position;
   if (!window->drag_scroll_timer)
     window->drag_scroll_timer = ecore_timer_add(1.0 / 60.0, explore_drag_scroll_tick, window);
}

static void
explore_drop_position(void *data, const Efl_Event *event)
{
   Explore_Window *window;
   const Efl_Ui_Drop_Event *drop;

   window = data;
   drop = event->info;
   if (explore_drop_has_files(drop->available_types))
     explore_drag_target_update(window, event->object, drop->position);
   else
     {
        if (window->drag_scroll_target == event->object) explore_drag_scroll_stop(window);
        explore_drop_hide(window, event->object);
     }
}

static void
explore_drop_left(void *data, const Efl_Event *event)
{
   Explore_Window *window;

   window = data;
   if (window->drag_scroll_target == event->object) explore_drag_scroll_stop(window);
   explore_drop_hide(window, event->object);
}

static void
explore_drop_decline(Explore_Window *window, const char *reason)
{
#if EXPLORE_HAVE_ECORE_X
   if (elm_win_xwindow_get(window->win))
     {
        ecore_x_dnd_send_status(EINA_FALSE, EINA_TRUE, (Ecore_X_Rectangle){0}, 0);
        ecore_x_dnd_send_finished();
     }
#endif
   explore_status_set(window, reason);
}

static void
explore_drop_received(void *data, const Efl_Event *event)
{
   Explore_Window *window, *source, *browser;
   const Eina_List *node;
   const Efl_Ui_Drop_Dropped_Event *drop;
   Elm_Object_Item *item;
   const char *directory;
   Eina_Bool queued;

   window = data;
   drop = event->info;
   item = NULL;
   directory = explore_drop_directory(window, event->object, drop->dnd.position, &item);
   explore_drag_scroll_stop(window);
   explore_drop_hide(window, event->object);
   if (!directory)
     {
        explore_drop_decline(window, _("This location does not accept file drops."));
        return;
     }
   source = window->native_drag_uri && explore_drag_is_local(window) ? window : NULL;
   if (!source)
     EINA_LIST_FOREACH(explore_application_windows(window), node, browser)
       if (browser->native_drag_uri && explore_drag_is_local(browser))
         {
            source = browser;
            break;
         }
   if (drop->action && !strcmp(drop->action, "move") && !source)
     {
        explore_drop_decline(window, _("External move declined. Use a copy drop or paste instead."));
        return;
     }
   if (source)
     {
        queued = explore_transfers_enqueue(window, source->native_drag_uri,
                                           strlen(source->native_drag_uri),
                                           directory, EINA_TRUE, EINA_FALSE);
#if EXPLORE_HAVE_ECORE_X
        /* No selection request is made for a local move, so finish the XDND
         * exchange explicitly when the destination is a different window. */
        if (source != window && elm_win_xwindow_get(window->win))
          {
             if (!queued) ecore_x_dnd_send_status(EINA_FALSE, EINA_TRUE, (Ecore_X_Rectangle){0}, 0);
             ecore_x_dnd_send_finished();
          }
#else
        (void)queued;
#endif
        free(source->native_drag_uri);
        source->native_drag_uri = NULL;
     }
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
   Explore_Pane *pane;
   Evas_Event_Mouse_Down *mouse;
   const Explore_File *file;
   Elm_Object_Item *item;

   pane = data;
   mouse = event;
   if (mouse->button != 1 || pane->window->dragging || pane->window->drag_visual) return;
   pane->window->active = pane;
   explore_navigation_update(pane->window);
   explore_transfer_pane_unbind(pane);
   item = explore_pane_item_at(pane, mouse->canvas.x, mouse->canvas.y);
   pane->drag_x = mouse->canvas.x;
   pane->drag_y = mouse->canvas.y;
   if (!item)
     {
        if (pane->items_grid)
          {
             pane->selection_pending = EINA_TRUE;
             elm_scroller_region_get(pane->items, &pane->selection_scroll_origin.x,
                                      &pane->selection_scroll_origin.y, NULL, NULL);
             elm_object_focus_set(pane->items, EINA_TRUE);
             mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
          }
        return;
     }
   if (pane->path && !strcmp(pane->path, EXPLORE_TRASH_PATH) &&
       !evas_key_modifier_is_set(mouse->modifiers, "Shift")) return;
   file = elm_object_item_data_get(item);
   efl_wref_add(item, &pane->drag_item);
   if (evas_key_modifier_is_set(mouse->modifiers, "Shift"))
     {
        pane->toggle_click = EINA_TRUE;
        pane->toggle_selected = pane->items_grid ? !elm_gengrid_item_selected_get(item) :
                                                    !elm_genlist_item_selected_get(item);
        return;
     }
   pane->drag_uri = explore_pane_selection_uri(pane, file->path);
   pane->drag_directory = file && file->directory;
   pane->drag_anchor_x = 0;
   pane->drag_anchor_y = 0;
   if (pane->drag_uri)
     {
        Evas_Object *visual;
        Eina_Rect area;

        visual = pane->items_grid ? elm_object_item_track(item) :
                                    elm_object_item_part_content_get(item, "elm.swallow.icon");
        if (visual)
          {
             area = efl_gfx_entity_geometry_get(visual);
             pane->drag_anchor_x = pane->drag_x - area.x;
             pane->drag_anchor_y = pane->drag_y - area.y;
             if (pane->items_grid) elm_object_item_untrack(item);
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
   Explore_Drag_Snapshot *copy;
   int width, height, stride;
   unsigned int *pixels;
   size_t row;

   copy = data;

   if (copy->pixels) return;
   evas_object_image_size_get(copy->snapshot, &width, &height);
   if (width != copy->width || height != copy->height) return;
   pixels = evas_object_image_data_get(copy->snapshot, EINA_FALSE);
   if (!pixels) return;
   stride = evas_object_image_stride_get(copy->snapshot);
   row = width * sizeof(*copy->pixels);

   if (stride >= (int)row)
     {
        int y;

        copy->pixels = malloc(row * height);
        if (copy->pixels)
          for (y = 0; y < height; y++)
            memcpy((unsigned char *)copy->pixels + row * y,
                   (const unsigned char *)pixels + (size_t)stride * y, row);
     }
   evas_object_image_data_set(copy->snapshot, pixels);
}

static unsigned int *
explore_drag_snapshot(Explore_Pane *pane, Elm_Object_Item *item, int *width, int *height)
{
   Evas *canvas;
   Evas_Object *track;
   int x, y, px, py, pw, ph;
   Explore_Drag_Snapshot copy;

   canvas = evas_object_evas_get(pane->items);
   track = elm_object_item_track(item);
   copy = (Explore_Drag_Snapshot){0};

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
   const char *file, *group;
   Evas_Object *source;

   file = NULL;
   group = NULL;
   source = item ? elm_object_item_part_content_get(item, "elm.swallow.icon") : NULL;

   if (source)
     {
        elm_image_file_get(source, &file, &group);
        evas_object_geometry_get(source, NULL, NULL, width, height);
     }
   if (file)
     {
        Evas_Object *image;

        image = elm_image_add(drag);

        if (elm_image_file_set(image, file, group)) return image;
        evas_object_del(image);
     }
   return explore_icon_add(window, drag, directory ? "folder" : "file");
}

static Evas_Object *
explore_drag_tile(Explore_Pane *pane, Evas_Object *drag, Elm_Object_Item *item)
{
   Explore_Window *window;
   const Explore_File *file;
   const char *group, *theme;
   Evas_Object *tile, *image;
   int width, height;
   char *name;

   window = pane->window;
   file = elm_object_item_data_get(item);
   group = window->widget_theme ? "elm/gengrid/item/explore/default" :
                                  "elm/gengrid/item/default/default";
   theme = window->widget_theme ? window->theme :
           elm_theme_group_path_find(elm_object_theme_get(pane->items), group);
   tile = elm_layout_add(drag);
   width = 0;
   height = 0;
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
   Explore_Window *window;
   Elm_Object_Item *item;
   Evas_Object *visual;
   int width, height;

   window = pane->window;
   item = pane->drag_item;
   visual = NULL;
   width = window->drag_width;
   height = window->drag_height;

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
   Eina_Size2D size;

   size = EINA_SIZE2D(width, height);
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
   const Explore_Window *window;

   window = pane->window;

   return EINA_POSITION2D(-MIN(MAX(pane->drag_anchor_x, 0), window->drag_width - 1),
                         -MIN(MAX(pane->drag_anchor_y, 0), window->drag_height - 1));
}

static Evas_Object *
explore_drag_target_at(Explore_Window *window, Eina_Position2D position)
{
   unsigned int i;
   Evas_Object *targets[] = {
      window->places, window->panes[0].items,
      window->view == EXPLORE_SPLIT ? window->panes[1].items : NULL
   };

   for (i = 0; i < EINA_C_ARRAY_LENGTH(targets); i++)
     {
        Evas_Object *target;

        target = targets[i];

        if (!target || !evas_object_visible_get(target)) continue;
        Eina_Rect area;

        area = efl_gfx_entity_geometry_get(target);

        if (eina_rectangle_coords_inside(&area.rect, position.x, position.y)) return target;
     }
   return NULL;
}

static Eina_Bool
explore_drag_start_native(Explore_Pane *pane)
{
   Explore_Window *window;
   Eina_Position2D offset;
   Eina_Size2D size;
   unsigned int seat;
   Eina_Content *content;
   Efl_Content *drag;
   Evas_Object *visual;
#if EXPLORE_HAVE_ECORE_X
   Ecore_X_Window source;
#endif

   window = pane->window;
   if (!elm_win_xwindow_get(window->win) && !elm_win_wl_window_get(window->win))
     return EINA_FALSE;

   offset = explore_drag_offset(pane);
   seat = explore_clipboard_seat(window->win);
   content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL(pane->drag_uri), "text/uri-list");
   if (!content) return EINA_FALSE;
   drag = efl_ui_dnd_drag_start(window->win, content, "copy", seat);
   if (!drag) return EINA_FALSE;
   visual = explore_drag_visual_add(pane, drag);
   if (visual)
     {
        size = EINA_SIZE2D(window->drag_width, window->drag_height);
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
#if EXPLORE_HAVE_ECORE_X
   source = elm_win_xwindow_get(window->win);
   if (source && ecore_x_keyboard_grab(source))
     {
        window->drag_keyboard_handler = ecore_event_handler_add(ECORE_EVENT_KEY_DOWN,
                                                               explore_drag_x11_key, window);
        if (!window->drag_keyboard_handler) ecore_x_keyboard_ungrab();
     }
#endif
   return EINA_TRUE;
}

static void
explore_pane_drag_move(void *data, Evas *canvas EINA_UNUSED,
                       Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane;
   Explore_Window *window;
   Evas_Event_Mouse_Move *mouse;
   Eina_Position2D position, offset;
   Evas_Object *target;

   pane = data;
   window = pane->window;
   mouse = event;
   position = EINA_POSITION2D(mouse->cur.canvas.x, mouse->cur.canvas.y);
   if (window->dragging || !(mouse->buttons & 1)) return;
   if (pane->selection_pending)
     {
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        explore_pane_rectangle_move(pane, position);
        return;
     }
   if (!pane->drag_uri) return;
   if (!window->drag_source)
     {
        if (abs(position.x - pane->drag_x) < ELM_SCALE_SIZE(8) &&
            abs(position.y - pane->drag_y) < ELM_SCALE_SIZE(8)) return;

        window->drag_width = ELM_SCALE_SIZE(34);
        window->drag_height = window->drag_width;
        if (window->view == EXPLORE_ICONS && pane->drag_item)
          window->drag_pixels = explore_drag_snapshot(pane, pane->drag_item,
                                                       &window->drag_width, &window->drag_height);
        window->drag_source = pane;
        elm_object_scroll_freeze_push(pane->items);
        window->drag_escape_grabbed = evas_object_key_grab(window->win, "Escape", 0, 0, EINA_TRUE);
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        if (explore_drag_start_native(pane)) return;

        window->drag_visual = explore_drag_visual_add(pane, window->win);
        if (!window->drag_visual)
          {
             explore_drag_clear(window);
             return;
          }
        evas_object_layer_set(window->drag_visual, EVAS_LAYER_MAX);
        evas_object_show(window->drag_visual);
     }

   mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   offset = explore_drag_offset(pane);
   evas_object_move(window->drag_visual, position.x + offset.x, position.y + offset.y);
   target = explore_drag_target_at(window, position);
   explore_drag_target_update(window, target, position);
}

static void
explore_pane_drag_release(void *data, Evas *canvas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Pane *pane;
   Explore_Window *window;
   Evas_Event_Mouse_Up *mouse;

   pane = data;
   window = pane->window;
   mouse = event;
   if (mouse->button != 1) return;
   if (window->dragging)
     {
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (pane->selection_pending)
     {
        if (pane->selection_outline)
          {
             pane->selection_pointer = EINA_POSITION2D(mouse->canvas.x, mouse->canvas.y);
             explore_pane_rectangle_update(pane);
          }
        else if (elm_gengrid_selected_items_get(pane->items))
          {
             explore_pane_icon_selection_clear(pane);
             explore_pane_status(pane);
          }
        explore_pane_rectangle_finish(pane, EINA_FALSE);
        if (pane->dirty && !pane->load) explore_pane_refresh(pane);
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        return;
     }
   if (pane->toggle_click && pane->drag_item &&
       pane->drag_item == explore_pane_item_at(pane, mouse->canvas.x, mouse->canvas.y))
     {
        if (pane->items_grid)
          elm_gengrid_item_selected_set(pane->drag_item, pane->toggle_selected);
        else
          elm_genlist_item_selected_set(pane->drag_item, pane->toggle_selected);
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
     }
   if (window->drag_source == pane && pane->drag_uri)
     {
        Eina_Position2D position;
        Evas_Object *target;
        Elm_Object_Item *item;
        const char *directory;

        position = EINA_POSITION2D(mouse->canvas.x, mouse->canvas.y);
        target = explore_drag_target_at(window, position);
        item = NULL;
        directory = target ? explore_drop_directory(window, target, position, &item) : NULL;
        mouse->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        explore_drag_clear(window);
        explore_drop_hide(window, window->drop_target);
        explore_drag_refresh_pending(window);
        if (directory)
          explore_transfers_enqueue(window, pane->drag_uri, strlen(pane->drag_uri),
                                    directory, EINA_TRUE, EINA_FALSE);
     }
   explore_transfer_pane_unbind(pane);
}

void
explore_transfer_pane_bind(Explore_Pane *pane)
{
   Evas_Object *items;

   items = pane->items;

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
        explore_drag_clear(pane->window);
        explore_drop_hide(pane->window, pane->window->drop_target);
        if (pane->window->dragging) explore_drag_cancel_native(pane->window);
        else explore_drag_refresh_pending(pane->window);
     }
   explore_pane_rectangle_finish(pane, EINA_FALSE);
   if (pane->items && pane->window->drag_scroll_target == pane->items)
     explore_drag_scroll_stop(pane->window);
   if (pane->items) explore_drop_hide(pane->window, pane->items);
   if (pane->drag_item) efl_wref_del(pane->drag_item, &pane->drag_item);
   pane->toggle_click = EINA_FALSE;
   free(pane->drag_uri);
   pane->drag_uri = NULL;
}
