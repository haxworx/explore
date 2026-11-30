#include "explore_chrome.h"

#include <Ecore_Evas.h>

#include <stdio.h>
#include <stdlib.h>

typedef struct
{
   const char *key;
   const char *classes[16];
} Explore_Palette;

static const Explore_Palette explore_palette[] = {
   { "body", { "/bg/normal/list", "/bg/normal/scroller/base",
               "/bg/normal/entry", "/bg/disabled/button" } },
   { "panel", { "/bg/normal/grid/item", "/bg/normal/list/item",
                "/bg/normal/menu/base", "/bg/normal/popup/base",
                "/bg/normal/hoversel/menu", "/bg/normal/hover/base", "/bg/normal/frame",
                "/bg/normal/hoversel/item" } },
   { "raised", { "/bg-alt/normal/grid/item", "/bg-alt/normal/list/item",
                 "/bg/normal/button", "/bg/normal/hoversel",
                 "/bg/normal/check/base", "/bg/normal/list/group",
                 "/bg/normal/grid/item/thumb", "/bg-alt/normal/list",
                 "/bg/normal/frame/title" } },
   { "selected", { "/bg/selected/grid/item", "/bg/selected/list/item",
                   "/bg/selected/menu/item/base", "/bg/pressed/button", "/bg/selected/hoversel/item",
                   "/bg/normal/entry/selection" } },
   { "accent", { "/fg/selected/check/check", "/fg/pressed/scroller/bar/horizontal",
                 "/fg/pressed/scroller/bar/vertical", "/bg/selected/entry/focus",
                 "/bg/selected/hoversel/menu/bar", "/fg/normal/entry/cursor",
                 "/fg/normal/entry/anchor", "/fg/pressed/panes/handle" } },
   { "ink", { "/fg/normal/button", "/fg/pressed/button", "/fg/normal/check/text",
              "/fg/normal/list/item", "/fg/selected/list/item", "/fg/normal/grid/item",
              "/fg/selected/grid/item", "/fg/normal/menu/item/text",
              "/fg/selected/menu/item/text", "/fg/normal/list/group",
              "/fg/normal/text", "/fg/normal/frame/title", "/fg/normal/popup/text/title",
              "/fg/normal/entry/text", "/fg/normal/hoversel/item", "/fg/normal/popup/text" } },
   { "muted", { "/fg/disabled/button", "/fg/disabled/grid/item",
                "/fg/disabled/list/item", "/fg/normal/panes/handle",
                "/fg/normal/separator/menu", "/fg/normal/menu/item/arrow",
                "/fg/normal/frame/separator", "/fg/normal/entry/text/guide",
                "/fg/normal/scroller/bar/vertical", "/fg/normal/scroller/bar/horizontal" } }
};

static void
explore_chrome_minimize(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   elm_win_iconified_set(data, EINA_TRUE);
}

static void
explore_chrome_maximize(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   elm_win_maximized_set(data, !elm_win_maximized_get(data));
}

static void
explore_chrome_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static void
explore_chrome_drag(void *data, Evas *canvas EINA_UNUSED, Evas_Object *part, void *event)
{
   Evas_Object *window = data;
   Evas_Event_Mouse_Down *mouse = event;
   Elm_Win_Move_Resize_Mode mode = (uintptr_t)evas_object_data_get(part, "explore.resize");

   if (mouse->button != 1) return;
   if (mode == ELM_WIN_MOVE_RESIZE_MOVE && (mouse->flags & EVAS_BUTTON_DOUBLE_CLICK))
     explore_chrome_maximize(window, NULL, NULL);
   else if (!elm_win_maximized_get(window))
     elm_win_move_resize_start(window, mode);
}

static void
explore_chrome_handles(Evas_Object *window, Evas_Object *layout)
{
   static const struct
   {
      const char *part, *cursor;
      Elm_Win_Move_Resize_Mode mode;
   } handles[] = {
      { "drag", NULL, ELM_WIN_MOVE_RESIZE_MOVE },
      { "toolbar.drag", NULL, ELM_WIN_MOVE_RESIZE_MOVE },
      { "resize.2", "top_side", ELM_WIN_MOVE_RESIZE_TOP },
      { "resize.4", "bottom_side", ELM_WIN_MOVE_RESIZE_BOTTOM },
      { "resize.8", "left_side", ELM_WIN_MOVE_RESIZE_LEFT },
      { "resize.16", "right_side", ELM_WIN_MOVE_RESIZE_RIGHT },
      { "resize.10", "top_left_corner", ELM_WIN_MOVE_RESIZE_TOP | ELM_WIN_MOVE_RESIZE_LEFT },
      { "resize.18", "top_right_corner", ELM_WIN_MOVE_RESIZE_TOP | ELM_WIN_MOVE_RESIZE_RIGHT },
      { "resize.12", "bottom_left_corner", ELM_WIN_MOVE_RESIZE_BOTTOM | ELM_WIN_MOVE_RESIZE_LEFT },
      { "resize.20", "bottom_right_corner", ELM_WIN_MOVE_RESIZE_BOTTOM | ELM_WIN_MOVE_RESIZE_RIGHT },
   };
   Evas_Object *edje = elm_layout_edje_get(layout);

   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(handles); i++)
     {
        Evas_Object *part = (Evas_Object *)edje_object_part_object_get(edje, handles[i].part);

        if (!part) continue;
        evas_object_data_set(part, "explore.resize", (void *)(uintptr_t)handles[i].mode);
        evas_object_event_callback_del_full(part, EVAS_CALLBACK_MOUSE_DOWN, explore_chrome_drag, window);
        evas_object_event_callback_add(part, EVAS_CALLBACK_MOUSE_DOWN, explore_chrome_drag, window);
        if (handles[i].cursor) elm_layout_part_cursor_set(layout, handles[i].part, handles[i].cursor);
     }
}

static void
explore_chrome_sync(void *data, Evas_Object *window, void *event EINA_UNUSED)
{
   Evas_Object *layout = data;
   Ecore_Evas *surface = ecore_evas_ecore_evas_get(evas_object_evas_get(window));
   Eina_Bool maximized = elm_win_maximized_get(window);

   elm_layout_signal_emit(layout, maximized ? "explore,maximized" : "explore,restored",
                          "explore");
   if (surface)
     {
        int inset = maximized ? 0 : 12;

        ecore_evas_shadow_geometry_set(surface, inset, inset, inset, maximized ? 0 : 16);
     }
}

Evas_Object *
explore_chrome_add(Evas_Object *window, Evas_Object *layout)
{
   static const char *labels[] = { "Minimize", "Maximize or restore", "Close" };
   static const Evas_Smart_Cb callbacks[] = {
      explore_chrome_minimize, explore_chrome_maximize, explore_chrome_close
   };
   Evas_Object *controls = elm_box_add(layout);

   elm_win_borderless_set(window, EINA_TRUE);
   evas_object_smart_callback_add(window, "maximized", explore_chrome_sync, layout);
   evas_object_smart_callback_add(window, "unmaximized", explore_chrome_sync, layout);
   elm_box_horizontal_set(controls, EINA_TRUE);
   elm_box_align_set(controls, 1.0, 0.5);
   elm_box_padding_set(controls, 4, 0);
   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(labels); i++)
     {
        Evas_Object *button = elm_button_add(controls);

        elm_object_tooltip_text_set(button, labels[i]);
        elm_object_tooltip_window_mode_set(button, EINA_FALSE);
        elm_object_tooltip_orient_set(button, ELM_TOOLTIP_ORIENT_BOTTOM_LEFT);
        elm_object_style_set(button, "explore/window");
        elm_access_info_set(button, ELM_ACCESS_INFO, labels[i]);
        evas_object_size_hint_min_set(button, 30, 25);
        evas_object_size_hint_align_set(button, 0.5, EVAS_HINT_FILL);
        evas_object_smart_callback_add(button, "clicked", callbacks[i], window);
        elm_box_pack_end(controls, button);
        evas_object_show(button);
     }
   evas_object_show(controls);
   return controls;
}

void
explore_chrome_palette_set(Evas_Object *layout, Eina_Bool stock)
{
   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(explore_palette); i++)
     {
        int r, g, b;
        const char *value = elm_layout_data_get(layout, explore_palette[i].key);

        Eina_Bool custom = !stock && value && sscanf(value, "%d %d %d", &r, &g, &b) == 3;

        for (unsigned int j = 0; j < EINA_C_ARRAY_LENGTH(explore_palette[i].classes); j++)
          {
             const char *name = explore_palette[i].classes[j];

             if (!name) break;
             if (custom)
               edje_color_class_set(name, r, g, b, 255, 255, 255, 255, 255, 255, 255, 255, 255);
             else
               edje_color_class_del(name);
          }
     }
}

void
explore_chrome_theme(Evas_Object *window, Evas_Object *layout,
                     Evas_Object *controls, const char *file)
{
   const char *icons[] = { "minimize", "maximize", "close" };
   Eina_List *buttons = elm_box_children_get(controls);
   Evas_Object *button;
   unsigned int index = 0;

   EINA_LIST_FREE(buttons, button)
     {
        Evas_Object *icon = elm_icon_add(button);
        char group[64];

        snprintf(group, sizeof(group), "explore/icon/%s", icons[index++]);
        elm_image_file_set(icon, file, group);
        evas_object_size_hint_min_set(icon, 16, 16);
        elm_object_content_set(button, icon);
     }
   elm_object_part_content_set(layout, "explore.controls", controls);
   elm_win_alpha_set(window, EINA_TRUE);
   explore_chrome_handles(window, layout);
   explore_chrome_sync(layout, window, NULL);
}
