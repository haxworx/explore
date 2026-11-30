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
               "/bg/disabled/button", "/bg/normal/progress/base" } },
   { "entry", { "/bg/normal/entry" } },
   { "panel", { "/bg/normal/list/item",
                "/bg/normal/menu/base", "/bg/normal/popup/base",
                "/bg/normal/hoversel/menu", "/bg/normal/hover/base", "/bg/normal/frame",
                "/bg/normal/hoversel/item" } },
   { "raised", { "/bg-alt/normal/list/item",
                 "/bg/normal/button", "/bg/normal/hoversel",
                 "/bg/normal/check/base", "/bg/normal/list/group",
                 "/bg/normal/grid/item/thumb", "/bg-alt/normal/list",
                 "/bg/normal/frame/title" } },
   { "selected", { "/bg/selected/grid/item", "/bg/selected/list/item",
                   "/bg/selected/menu/item/base", "/bg/pressed/button", "/bg/selected/hoversel/item",
                   "/bg/normal/entry/selection" } },
   { "accent", { "/fg/selected/check/check", "/fg/normal/scroller/bar/horizontal",
                 "/fg/normal/scroller/bar/vertical", "/bg/selected/entry/focus",
                 "/bg/selected/hoversel/menu/bar", "/fg/normal/progress/bar", "/fg/normal/progress/pulse",
                 "/fg/normal/entry/cursor",
                 "/fg/normal/entry/anchor", "/fg/pressed/panes/handle" } },
   { "ink", { "/fg/normal/button", "/fg/pressed/button", "/fg/normal/check/text",
              "/fg/normal/list/item", "/fg/selected/list/item", "/fg/normal/grid/item",
              "/fg/selected/grid/item", "/fg/normal/menu/item/text",
              "/fg/selected/menu/item/text", "/fg/normal/list/group",
              "/fg/normal/text", "/fg/normal/frame/title", "/fg/normal/popup/text/title",
              "/fg/normal/entry/text", "/fg/normal/hoversel/item", "/fg/normal/popup/text" } },
   { "scrollbar_pressed", { "/fg/pressed/scroller/bar/vertical",
                             "/fg/pressed/scroller/bar/horizontal" } },
   { "muted", { "/fg/disabled/button", "/fg/disabled/grid/item",
                "/fg/disabled/list/item", "/fg/normal/panes/handle",
                "/fg/normal/separator/menu", "/fg/normal/menu/item/arrow",
                "/fg/normal/frame/separator", "/fg/normal/entry/text/guide",
                "/fg/disabled/scroller/bar/vertical", "/fg/disabled/scroller/bar/horizontal" } }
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
   Evas_Object *window;

   window = data;
   if (evas_object_data_get(window, "explore.confirm.close"))
     evas_object_smart_callback_call(window, "delete,request", NULL);
   else evas_object_del(window);
}

static void
explore_chrome_drag(void *data, Evas *canvas EINA_UNUSED, Evas_Object *part, void *event)
{
   Evas_Object *window;
   Evas_Event_Mouse_Down *mouse;
   Elm_Win_Move_Resize_Mode mode;

   window = data;
   mouse = event;
   mode = (uintptr_t)evas_object_data_get(part, "explore.resize");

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
   Evas_Object *edje;
   unsigned int i;

   edje = elm_layout_edje_get(layout);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(handles); i++)
     {
        Evas_Object *part;

        part = (Evas_Object *)edje_object_part_object_get(edje, handles[i].part);

        if (!part) continue;
        evas_object_data_set(part, "explore.resize", (void *)(uintptr_t)handles[i].mode);
        evas_object_event_callback_del_full(part, EVAS_CALLBACK_MOUSE_DOWN, explore_chrome_drag, window);
        evas_object_event_callback_add(part, EVAS_CALLBACK_MOUSE_DOWN, explore_chrome_drag, window);
        if (handles[i].cursor)
          elm_layout_part_cursor_set(layout, handles[i].part, handles[i].cursor);
     }
}

static void
explore_chrome_control_icon(Evas_Object *button, const char *file, const char *group,
                            Eina_Bool compact)
{
   Evas_Object *icon = elm_object_content_get(button);
   int size = ELM_SCALE_SIZE(compact ? 17 : 22);

   if (!icon)
     {
        icon = elm_icon_add(button);
        elm_object_content_set(button, icon);
        evas_object_show(icon);
     }
   evas_object_size_hint_min_set(icon, size, size);
   evas_object_size_hint_max_set(icon, size, size);
   elm_image_file_set(icon, file, group);
}

static void
explore_chrome_sync(void *data, Evas_Object *window, void *event EINA_UNUSED)
{
   Evas_Object *layout;
   Ecore_Evas *surface;
   Eina_Bool maximized;
   int inset;

   layout = data;
   surface = ecore_evas_ecore_evas_get(evas_object_evas_get(window));
   maximized = elm_win_maximized_get(window);

   if (elm_win_borderless_get(window))
     {
        Evas_Object *button = evas_object_data_get(layout, "explore.maximize_button");
        const char *file;

        elm_layout_signal_emit(layout, maximized ? "explore,maximized" : "explore,restored",
                               "explore");
        elm_layout_file_get(layout, &file, NULL);
        if (button && file)
          {
             explore_chrome_control_icon(button, file, maximized ? "explore/icon/restore" :
                                                                    "explore/icon/maximize",
                                         elm_layout_data_get(layout, "retro_artwork") != NULL);
             elm_object_tooltip_text_set(button, maximized ? "Restore" : "Maximize");
          }
     }
   if (surface)
     {
        inset = maximized || !elm_win_borderless_get(window) ? 0 : 12;

        if (inset && elm_layout_data_get(layout, "retro_artwork"))
          ecore_evas_shadow_geometry_set(surface, 3, 3, 4, 4);
        else
          ecore_evas_shadow_geometry_set(surface, inset, inset, inset, inset ? 16 : 0);
     }
}

Evas_Object *
explore_chrome_add(Evas_Object *window, Evas_Object *layout)
{
   static const char *labels[] = { "Minimize", "Maximize or restore", "Close" };
   static const Evas_Smart_Cb callbacks[] = {
      explore_chrome_minimize, explore_chrome_maximize, explore_chrome_close
   };
   Evas_Object *controls;
   unsigned int i;

   controls = elm_box_add(layout);

   evas_object_smart_callback_add(window, "maximized", explore_chrome_sync, layout);
   evas_object_smart_callback_add(window, "unmaximized", explore_chrome_sync, layout);
   elm_box_horizontal_set(controls, EINA_TRUE);
   elm_box_align_set(controls, 1.0, 0.5);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(labels); i++)
     {
        Evas_Object *button;
        int size;

        button = elm_button_add(controls);
        size = ELM_SCALE_SIZE(30);

        elm_object_tooltip_text_set(button, labels[i]);
        elm_object_tooltip_window_mode_set(button, EINA_FALSE);
        elm_object_tooltip_orient_set(button, ELM_TOOLTIP_ORIENT_BOTTOM_LEFT);
        elm_object_style_set(button, "explore/window");
        elm_access_info_set(button, ELM_ACCESS_INFO, labels[i]);
        evas_object_size_hint_min_set(button, size, size);
        evas_object_size_hint_max_set(button, size, size);
        evas_object_size_hint_align_set(button, 0.5, 0.5);
        evas_object_smart_callback_add(button, "clicked", callbacks[i], window);
        elm_box_pack_end(controls, button);
        if (callbacks[i] == explore_chrome_maximize)
          evas_object_data_set(layout, "explore.maximize_button", button);
        evas_object_show(button);
     }
   evas_object_show(controls);
   return controls;
}

void
explore_chrome_palette_set(Evas_Object *layout, Eina_Bool stock)
{
   static const char *const grid_classes[] = {
      "/bg/normal/grid/item", "/bg-alt/normal/grid/item"
   };
   unsigned int i, j;
   int r, g, b;
   const char *value, *name;
   Eina_Bool custom;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_palette); i++)
     {
        value = elm_layout_data_get(layout, explore_palette[i].key);
        custom = !stock && value && sscanf(value, "%d %d %d", &r, &g, &b) == 3;
        for (j = 0; j < EINA_C_ARRAY_LENGTH(explore_palette[i].classes); j++)
          {
             name = explore_palette[i].classes[j];
             if (!name) break;
             if (custom)
               edje_color_class_set(name, r, g, b, 255, 255, 255, 255, 255, 255, 255, 255, 255);
             else
               edje_color_class_del(name);
          }
     }

   value = elm_layout_data_get(layout, "panel");
   custom = !stock && value && sscanf(value, "%d %d %d", &r, &g, &b) == 3;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(grid_classes); i++)
     {
        if (custom)
          edje_color_class_set(grid_classes[i], r, g, b, 255,
                                255, 255, 255, 255, 255, 255, 255, 255);
        else
          edje_color_class_del(grid_classes[i]);
     }
}

void
explore_chrome_background_set(Evas_Object *window, Evas_Object *layout, Eina_Bool stock)
{
   Evas_Object *background;

   background = evas_object_data_get(window, "explore.stock_background");
   if (!stock)
     {
        if (background)
          {
             evas_object_data_del(window, "explore.stock_background");
             evas_object_del(background);
          }
        return;
     }
   if (background) return;

   background = elm_bg_add(window);
   if (!background) return;
   evas_object_data_set(window, "explore.stock_background", background);
   evas_object_size_hint_weight_set(background, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_pass_events_set(background, EINA_TRUE);
   elm_win_resize_object_add(window, background);
   evas_object_stack_below(background, layout);
   evas_object_show(background);
}

void
explore_chrome_theme(Evas_Object *window, Evas_Object *layout,
                     Evas_Object *controls, const char *file)
{
   static const char *groups[] = {
      "explore/icon/minimize", "explore/icon/maximize", "explore/icon/close"
   };
   Eina_List *buttons;
   Evas_Object *button;

   unsigned int index;
   Eina_Bool custom, retro;

   custom = elm_layout_data_get(layout, "custom_chrome") != NULL;
   retro = elm_layout_data_get(layout, "retro_artwork") != NULL;
   elm_win_borderless_set(window, custom);
   elm_win_alpha_set(window, custom);
   explore_chrome_background_set(window, layout, !custom);
   if (!custom)
     {
        evas_object_hide(controls);
        explore_chrome_sync(layout, window, NULL);
        return;
     }

   buttons = elm_box_children_get(controls);
   index = 0;

   EINA_LIST_FREE(buttons, button)
     {
        int size = ELM_SCALE_SIZE(retro ? 25 : 30);
        const char *style = "explore/window";

        if (retro) style = index == EINA_C_ARRAY_LENGTH(groups) - 1 ?
                           "explore/close" : "explore/window/compact";
        elm_object_style_set(button, style);
        evas_object_size_hint_min_set(button, size, size);
        evas_object_size_hint_max_set(button, size, size);
        if (index < EINA_C_ARRAY_LENGTH(groups))
          explore_chrome_control_icon(button, file, groups[index++], retro);
     }
   elm_object_part_content_set(layout, "explore.controls", controls);
   evas_object_show(controls);
   explore_chrome_sync(layout, window, NULL);
   explore_chrome_handles(window, layout);
   if (retro) elm_layout_signal_emit(layout, "explore,enter", "explore");
}

void
explore_chrome_dialog_theme(Evas_Object *window, Elm_Theme *theme, const char *file,
                            Evas_Object *content)
{
   Evas_Object *layout = evas_object_data_get(window, "explore.dialog.layout");
   Evas_Object *controls;

   elm_object_theme_set(window, theme);
   if (!layout)
     {
        layout = elm_layout_add(window);
        if (!layout)
          {
             elm_win_resize_object_add(window, content);
             return;
          }
        evas_object_data_set(window, "explore.dialog.layout", layout);
        evas_object_data_set(layout, "explore.dialog.controls", explore_chrome_add(window, layout));
        evas_object_size_hint_weight_set(layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
        elm_win_resize_object_add(window, layout);
        evas_object_show(layout);
     }

   controls = evas_object_data_get(layout, "explore.dialog.controls");
   if (elm_layout_data_get(layout, "custom_chrome"))
     elm_object_part_content_unset(layout, "explore.controls");
   if (content)
     evas_object_data_set(layout, "explore.dialog.content", content);
   else
     content = evas_object_data_get(layout, "explore.dialog.content");
   elm_object_part_content_unset(layout, "explore.workspace");
   if (elm_layout_file_set(layout, file, "explore/details"))
     {
        explore_chrome_theme(window, layout, controls, file);
        elm_object_part_text_set(layout, "title", elm_win_title_get(window));
     }
   if (content) elm_object_part_content_set(layout, "explore.workspace", content);
}

Evas_Object *
explore_chrome_popup_add(Evas_Object *parent, Evas_Object *layout)
{
   Evas_Object *popup = elm_popup_add(parent);

   if (popup && elm_layout_data_get(layout, "retro_artwork"))
     elm_object_style_set(popup, "explore/dialog");
   return popup;
}

void
explore_chrome_entry_style(Evas_Object *entry, Evas_Object *layout, Eina_Bool themed)
{
   const char *ink = elm_layout_data_get(layout, "ink");
   unsigned int r, g, b;
   char style[40];

   if (elm_entry_text_style_user_peek(entry)) elm_entry_text_style_user_pop(entry);
   if (themed && ink && sscanf(ink, "%u %u %u", &r, &g, &b) == 3)
     {
        snprintf(style, sizeof(style), "DEFAULT='color=#%02x%02x%02x'", r & 255, g & 255, b & 255);
        elm_entry_text_style_user_push(entry, style);
     }
}
