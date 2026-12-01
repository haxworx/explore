#define _GNU_SOURCE
#include <Elementary.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <locale.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "explore_i18n.h"
#include "explore_chrome.h"
#include "explore_window.h"
#include "explore_properties.h"
#include "explore_places.h"
#include "explore_clipboard.h"
#include "explore_transfers.h"

#include "explore_themes.h"

static Explore_Window *retired_windows;
static Ecore_Job *retired_windows_job;

Explore_Window *
explore_service_window(Explore_Window *window)
{
   return window->service ? window->service : window;
}

const Eina_List *
explore_application_windows(const Explore_Window *window)
{
   return window->service ? window->service->windows : window->windows;
}

Eina_List **
explore_application_favorites(Explore_Window *window)
{
   return &explore_service_window(window)->settings.favorites;
}

void
explore_windows_refresh_favorites(Explore_Window *window)
{
   const Eina_List *windows, *node;
   Explore_Window *browser;

   windows = explore_application_windows(window);
   if (!windows) explore_places_theme(window);
   EINA_LIST_FOREACH(windows, node, browser)
     explore_places_theme(browser);
}

Eina_Bool
explore_application_dragging(const Explore_Window *window)
{
   const Eina_List *node;
   const Explore_Window *browser;

   if (window->drag_source || window->dragging) return EINA_TRUE;
   EINA_LIST_FOREACH(explore_application_windows(window), node, browser)
     if (browser->drag_source || browser->dragging) return EINA_TRUE;
   return EINA_FALSE;
}

Evas_Object *
explore_icon_add(Explore_Window *window, Evas_Object *parent, const char *name)
{
   static const struct
   {
      const char *name, *standard, *fallback;
   } icons[] = {
      { "back", "go-previous", "arrow_left" },
      { "forward", "go-next", "arrow_right" },
      { "up", "go-up", "arrow_up" },
      { "home", "go-home", "home" },
      { "refresh", "view-refresh", "refresh" },
      { "plus", "list-add", "add" },
      { "palette", "preferences-desktop-theme", "preferences-system" },
      { "split", "view-split-left-right", "view-list-details" },
      { "list", "view-list-details", "list" },
      { "grid", "view-grid", "view-list-icons" },
      { "size", "zoom-in", "zoom" },
      { "search", "edit-find", "search" },
      { "hidden", "view-hidden-files", "user-invisible" },
      { "visible", "view-visible", "user-available" },
      { "trash", "user-trash", "delete" },
      { "transfers", "folder-download", "go-down" },
      { "about", "help-about", "info" },
      { "open", "document-open", "folder" },
      { "cut", "edit-cut", "cut" },
      { "copy", "edit-copy", "copy" },
      { "paste", "edit-paste", "paste" },
      { "rename", "document-edit", "edit" },
      { "favorite", "emblem-favorite", "star" },
      { "unfavorite", "list-remove", "remove" },
      { "delete", "edit-delete", "delete" },
      { "properties", "document-properties", "info" },
      { "new_folder", "folder-new", "folder" },
      { "untrash", "edit-undo", "go-previous" },
      { "photo", "image-x-generic", "preferences-desktop-wallpaper" },
      { "file", "text-x-generic", "file" },
      { "folder", "folder", "folder" },
   };
   Evas_Object *icon;
   char group[64];
   unsigned int i;

   icon = elm_icon_add(parent);
   if (!window->widget_theme && !strcmp(name, "menu") &&
       elm_icon_standard_set(icon, "menu"))
     goto sized;
   if (window->theme && (window->widget_theme || !strcmp(name, "menu")))
     {
        snprintf(group, sizeof(group), "explore/action/%s", name);
        if (edje_file_group_exists(window->theme, group) &&
            elm_image_file_set(icon, window->theme, group))
          goto sized;

        snprintf(group, sizeof(group), "explore/icon/%s", name);
        if (elm_image_file_set(icon, window->theme, group))
          goto sized;
     }
   for (i = 0; i < EINA_C_ARRAY_LENGTH(icons); i++)
     if (!strcmp(name, icons[i].name))
       {
          if (elm_icon_standard_set(icon, icons[i].standard) ||
              elm_icon_standard_set(icon, icons[i].fallback))
            goto sized;
          break;
       }
   elm_icon_standard_set(icon, "folder");

sized:
   evas_object_size_hint_min_set(icon, 20, 20);
   return icon;
}

void
explore_context_item(Explore_Window *window, Evas_Object *menu, const char *icon,
                     const char *label, Evas_Smart_Cb action, void *data, Eina_Bool enabled)
{
   Elm_Object_Item *item = elm_menu_item_add(menu, NULL, NULL, label, action, data);

   if (!item) return;
   elm_object_item_part_content_set(item, NULL, explore_icon_add(window, menu, icon));
   elm_object_item_disabled_set(item, !enabled);
}

void
explore_status_set(Explore_Window *window, const char *message)
{
   char *markup;

   if (!window->status && window->status_window) window = window->status_window;
   if (!window->status) return;
   markup = elm_entry_utf8_to_markup(message);

   elm_object_text_set(window->status,
                       eina_slstr_printf("<align=right>%s</align>", markup ? markup : ""));
   if (window->widget_theme)
     elm_object_part_text_set(window->layout, "explore.status.label", message);
   free(markup);
}

static void
explore_preferences_written(void *owner, void *data)
{
   Explore_Window *window;
   Explore_Settings_Write *write;

   window = owner;
   write = data;

   if (!write->saved) fprintf(stderr, _("Explore: could not save settings\n"));
   if (window->settings_dirty) explore_preferences_changed(window);
}

void
explore_preferences_changed(Explore_Window *window)
{
   Explore_Settings_Write *write;
   Explore_Window *service;

   service = explore_service_window(window);
   if (service != window)
     {
        Eina_List *favorites;

        favorites = service->settings.favorites;
        service->settings = window->settings;
        service->settings.favorites = favorites;
        window = service;
     }
   if (window->settings_job)
     {
        window->settings_dirty = EINA_TRUE;
        return;
     }
   window->settings_dirty = EINA_FALSE;
   write = explore_settings_write_new(&window->settings);
   if (!write) return;
   explore_job_start(&window->settings_job, explore_settings_write_run,
                     explore_preferences_written, explore_settings_write_free, window, write);
}

static Evas_Object *
explore_button_add(Evas_Object *box, const char *label, Evas_Smart_Cb cb, void *data)
{
   Evas_Object *button;

   button = elm_button_add(box);

   elm_object_text_set(button, label);
   evas_object_size_hint_align_set(button, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_smart_callback_add(button, "clicked", cb, data);
   elm_box_pack_end(box, button);
   evas_object_show(button);
   return button;
}

void
explore_navigation_update(Explore_Window *window)
{
   Explore_Pane *pane;
   Eina_List *current;

   pane = window->active;

   if (!pane) return;
   current = pane->history_current;
   elm_object_disabled_set(window->back, !current || !eina_list_prev(current));
   elm_object_disabled_set(window->forward, !current || !eina_list_next(current));
   elm_object_disabled_set(window->up, !pane->path || (!strcmp(pane->path, "/") || !strcmp(pane->path, EXPLORE_TRASH_PATH)));
}

static void
explore_back(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;

   explore_pane_history_go(window->active, EINA_FALSE);
}

static void
explore_forward(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;

   explore_pane_history_go(window->active, EINA_TRUE);
}

static void
explore_up_go(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Window *window;
   char *path;

   window = data;

   if (window->active->path && asprintf(&path, "%s/..", window->active->path) >= 0)
     {
        explore_pane_go(window->active, path);
        free(path);
     }
}

static const char *explore_size_labels[] = { N_("Small"), N_("Medium"), N_("Large") };

static void
explore_toolbar_motion(Evas_Object *button, const char *signal)
{
   Evas_Object *icon = elm_object_content_get(button);
   Evas_Object *glyph;

   if (!icon) return;
   glyph = elm_image_object_get(icon);
   if (glyph && !strcmp(evas_object_type_get(glyph), "edje"))
     edje_object_signal_emit(glyph, signal, "explore");
}

static void
explore_toolbar_hover(void *data EINA_UNUSED, Evas *canvas EINA_UNUSED,
                      Evas_Object *button, void *event EINA_UNUSED)
{
   explore_toolbar_motion(button, "explore,icon,hover");
}

static void
explore_toolbar_click(void *data EINA_UNUSED, Evas_Object *button, void *event EINA_UNUSED)
{
   explore_toolbar_motion(button, "explore,icon,click");
}

static Evas_Object *
explore_toolbar_separator_add(Evas_Object *toolbar)
{
   Evas_Object *slot = elm_box_add(toolbar);
   Evas_Object *line = evas_object_rectangle_add(evas_object_evas_get(slot));

   evas_object_size_hint_min_set(line, ELM_SCALE_SIZE(1), ELM_SCALE_SIZE(16));
   evas_object_size_hint_max_set(line, ELM_SCALE_SIZE(1), ELM_SCALE_SIZE(16));
   evas_object_size_hint_min_set(slot, ELM_SCALE_SIZE(9), ELM_SCALE_SIZE(16));
   evas_object_pass_events_set(line, EINA_TRUE);
   evas_object_data_set(slot, "explore.separator.line", line);
   elm_box_pack_end(slot, line);
   elm_box_pack_end(toolbar, slot);
   evas_object_show(line);
   evas_object_show(slot);
   return slot;
}

static void
explore_toolbar_separator_theme(Explore_Window *window, Eina_Bool vertical)
{
   const char *edge = elm_layout_data_get(window->layout, "menu_edge");
   Evas_Object *line = evas_object_data_get(window->toolbar_separator, "explore.separator.line");
   int r = 128, g = 128, b = 128, a = 255;
   int width = ELM_SCALE_SIZE(vertical ? 16 : 1);
   int height = ELM_SCALE_SIZE(vertical ? 1 : 16);

   evas_object_size_hint_min_set(line, width, height);
   evas_object_size_hint_max_set(line, width, height);
   evas_object_size_hint_min_set(window->toolbar_separator,
                                 ELM_SCALE_SIZE(vertical ? 16 : 9),
                                 ELM_SCALE_SIZE(vertical ? 9 : 16));
   if (edge) sscanf(edge, "%d %d %d %d", &r, &g, &b, &a);
   evas_object_color_set(line, r * a / 255, g * a / 255, b * a / 255, a);
}

static void
explore_toolbar_icon(Explore_Window *window, Evas_Object *button,
                     const char *icon, const char *hint)
{
   int size, configured_size;
   const char *button_size = elm_layout_data_get(window->layout, "toolbar_button_size");
   Eina_Bool efm = elm_layout_data_get(window->layout, "efm_toolbar") != NULL;

   size = efm || window->widget_theme ? ELM_SCALE_SIZE(28) : 0;
   if (button_size && sscanf(button_size, "%d", &configured_size) == 1 && configured_size > 0)
     size = ELM_SCALE_SIZE(configured_size);
   elm_object_style_set(button, efm ? "explore/efm" : size ? "explore/toolbar" : "default");
   elm_object_content_set(button, explore_icon_add(window, button, icon));
   if (!evas_object_data_get(button, "explore.icon_motion"))
     {
        evas_object_data_set(button, "explore.icon_motion", button);
        evas_object_event_callback_add(button, EVAS_CALLBACK_MOUSE_IN, explore_toolbar_hover, NULL);
        evas_object_smart_callback_add(button, "clicked", explore_toolbar_click, NULL);
     }
   efl_gfx_hint_size_min_set(button, EINA_SIZE2D(size, size));
   evas_object_size_hint_max_set(button, size ? size : -1, size ? size : -1);
   evas_object_size_hint_align_set(button, 0.5, 0.5);
   elm_object_access_info_set(button, hint);
   elm_object_tooltip_text_set(button, hint);
}

static void
explore_toolbar_state(Explore_Window *window)
{
   static const char *views[] = { "split", "list", "grid" };
   static const char *labels[] = { N_("Split"), N_("List"), N_("Icons") };
   char hint[80];

   snprintf(hint, sizeof(hint), _("View: %s"), _(labels[window->view]));
   explore_toolbar_icon(window, window->view_menu, views[window->view], hint);
}

static void
explore_toolbar_location(Explore_Window *window)
{
   Explore_Pane *pane = &window->panes[0];
   Eina_Bool vertical = elm_layout_data_get(window->layout, "vertical_toolbar") != NULL;
   Eina_Bool single = window->view != EXPLORE_SPLIT && window->widget_theme != NULL;
   Eina_Bool dedicated = single && edje_object_part_exists(elm_layout_edje_get(window->layout), "explore.path");
   Eina_Bool toolbar = single && !vertical && !dedicated &&
                      !elm_layout_data_get(window->layout, "places_on_right");

   evas_object_size_hint_weight_set(window->toolbar_spacer, toolbar || vertical ? 0 : EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(window->toolbar_spacer, EVAS_HINT_FILL, 0.5);

   if (toolbar == window->path_in_toolbar && dedicated == window->path_in_display) return;
   if (window->path_in_display)
     elm_object_part_content_unset(window->layout, "explore.path");
   else if (window->path_in_toolbar)
     elm_box_unpack(window->toolbar, pane->path_entry);
   else elm_box_unpack(pane->box, pane->path_entry);

   if (dedicated)
     elm_object_part_content_set(window->layout, "explore.path", pane->path_entry);
   else if (toolbar)
     elm_box_pack_before(window->toolbar, pane->path_entry, window->toolbar_spacer);
   else elm_box_pack_start(pane->box, pane->path_entry);
   evas_object_show(pane->path_entry);
   window->path_in_toolbar = toolbar;
   window->path_in_display = dedicated;
}

static void
explore_view_surface_update(Explore_Window *window)
{
   elm_layout_signal_emit(window->layout, window->view == EXPLORE_ICONS ?
                          "explore,view,icons" : "explore,view,list", "explore");
}

static void
explore_view_select(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Window *window;
   Explore_View view;

   window = data;
   view = (Explore_View)(uintptr_t)elm_object_item_data_get(event_info);

   if (view == EXPLORE_SPLIT && window->view != EXPLORE_SPLIT)
     {
        elm_box_unpack(window->workspace, window->panes[0].box);
        elm_object_part_content_set(window->split, "left", window->panes[0].box);
        elm_box_pack_end(window->workspace, window->split);
        evas_object_show(window->split);
     }
   else if (view != EXPLORE_SPLIT && window->view == EXPLORE_SPLIT)
     {
        elm_box_unpack(window->workspace, window->split);
        evas_object_hide(window->split);
        elm_object_part_content_unset(window->split, "left");
        elm_box_pack_end(window->workspace, window->panes[0].box);
        evas_object_show(window->panes[0].box);
        window->active = &window->panes[0];
     }
   if (view != EXPLORE_ICONS) explore_previews_reset(window->previews);
   window->view = view;
   explore_toolbar_location(window);
   explore_view_surface_update(window);
   if (window->settings.view != (int)view)
     {
        window->settings.view = view;
        explore_preferences_changed(window);
     }
   explore_pane_render(&window->panes[0]);
   explore_pane_render(&window->panes[1]);
   explore_toolbar_state(window);
   explore_navigation_update(window);
   explore_pane_status(window->active);
}

static Eina_Bool
explore_theme_set(Explore_Window *window, const char *name)
{
   char *path = explore_theme_path(window, name);
   Elm_Theme *theme = NULL;
   Eina_Bool stock = !strcmp(name, explore_themes[0].name);

   if (!path) return EINA_FALSE;
   theme = elm_theme_new();
   if (theme)
     {
        elm_theme_ref_set(theme, elm_theme_default_get());
        elm_theme_overlay_add(theme, path);
     }
   if (theme && window->actions_in_header)
     elm_object_part_content_unset(window->layout, "explore.actions");
   if (theme && elm_layout_file_set(window->layout, path, "explore/window"))
     {
        elm_object_theme_set(window->win, theme);
        explore_chrome_palette_set(window->layout, stock);
        if (window->widget_theme) elm_theme_free(window->widget_theme);
        free(window->theme);
        window->widget_theme = stock ? NULL : theme;
        if (stock) elm_theme_free(theme);
        window->theme = path;
        return EINA_TRUE;
     }
   if (theme) elm_theme_free(theme);
   free(path);
   return EINA_FALSE;
}

static Eina_Bool
explore_theme_config_changed(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;
   /* Elementary can clear Edje color overrides when its configuration reloads. */
   explore_chrome_palette_set(window->layout, window->settings.theme == 0);
   return ECORE_CALLBACK_PASS_ON;
}

static void
explore_theme_labels_update(Explore_Window *window)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     {
        explore_chrome_entry_style(window->panes[i].path_entry, window->layout, !!window->widget_theme);
        explore_chrome_entry_style(window->panes[i].filter_entry, window->layout, !!window->widget_theme);
     }
   if (window->widget_theme)
     {
        const char *status = elm_object_text_get(window->status);
        char *plain = status ? elm_entry_markup_to_utf8(status) : NULL;

        elm_object_part_text_set(window->layout, "explore.status.label", plain ? plain : "");
        evas_object_hide(window->status);
        free(plain);
     }
   else
     {
        elm_object_part_content_set(window->layout, "explore.status", window->status);
        evas_object_show(window->status);
     }
}

static void
explore_about_deleted(void *data, Evas *canvas EINA_UNUSED, Evas_Object *obj EINA_UNUSED,
                      void *event EINA_UNUSED)
{
   Explore_Window *owner = data;

   owner->about_window = NULL;
}

static void
explore_about_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static void
explore_about_show(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *owner = data;
   Evas_Object *window, *body, *logo, *label;

   if (owner->about_window)
     {
        elm_win_raise(owner->about_window);
        elm_win_activate(owner->about_window);
        return;
     }

   window = elm_win_add(owner->win, "explore-about", ELM_WIN_DIALOG_BASIC);
   if (!window) return;
   owner->about_window = window;
   evas_object_event_callback_add(window, EVAS_CALLBACK_DEL, explore_about_deleted, owner);
   elm_win_title_set(window, _("About Explore"));
   elm_win_autodel_set(window, EINA_TRUE);
   elm_win_focus_highlight_enabled_set(window, EINA_TRUE);

   body = elm_box_add(window);
   elm_box_padding_set(body, 0, ELM_SCALE_SIZE(10));
   evas_object_size_hint_weight_set(body, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(body, EVAS_HINT_FILL, EVAS_HINT_FILL);
   explore_chrome_dialog_theme(window, owner->widget_theme, owner->theme,
                               "explore/about", body);
   evas_object_show(body);

   logo = elm_image_add(body);
   elm_image_file_set(logo, owner->theme, "explore/icon/application");
   evas_object_size_hint_min_set(logo, ELM_SCALE_SIZE(80), ELM_SCALE_SIZE(80));
   evas_object_size_hint_max_set(logo, ELM_SCALE_SIZE(80), ELM_SCALE_SIZE(80));
   elm_box_pack_end(body, logo);
   evas_object_show(logo);

   label = elm_label_add(body);
   elm_object_text_set(label, eina_slstr_printf("<align=center><b>Explore</b><br/>%s<br/>%s</align>",
                       _("A Simple File Manager"),
                       eina_slstr_printf(_("Version %s"), EXPLORE_VERSION)));
   elm_box_pack_end(body, label);
   evas_object_show(label);

   label = elm_label_add(body);
   elm_object_text_set(label, eina_slstr_printf("<align=center>%s<br/>netstar@netstar.im<br/>%s</align>",
                       eina_slstr_printf(_("Copyright © %s"), "2026 Alastair Poole"), _("ISC License")));
   elm_box_pack_end(body, label);
   evas_object_show(label);

   explore_button_add(body, _("Close"), explore_about_close, window);
   evas_object_size_hint_min_set(window, ELM_SCALE_SIZE(340), ELM_SCALE_SIZE(300));
   evas_object_resize(window, ELM_SCALE_SIZE(340), ELM_SCALE_SIZE(300));
   evas_object_show(window);
}

static void
explore_toolbar_actions_theme(Explore_Window *window)
{
   Evas_Object *button = window->actions_button;
   Eina_Bool custom = elm_layout_data_get(window->layout, "custom_chrome") != NULL;

   explore_toolbar_icon(window, button, "menu", _("Application menu"));
   if (custom)
     {
        if (!window->actions_in_header) elm_box_unpack(window->toolbar, button);
        elm_object_style_set(button, "explore/header/menu");
        evas_object_size_hint_min_set(elm_object_content_get(button), 0, 0);
        evas_object_size_hint_min_set(button, 0, 0);
        evas_object_size_hint_max_set(button, -1, -1);
        elm_object_part_content_set(window->layout, "explore.actions", button);
     }
   else if (window->actions_in_header) elm_box_pack_start(window->toolbar, button);
   evas_object_show(button);
   window->actions_in_header = custom;
}

static void
explore_dock_update(Explore_Window *window)
{
   Eina_Bool visible;

   if (!window->win || !elm_layout_data_get(window->layout, "bottom_dock")) return;
   visible = window->dock_hovered || window->dock_focused ||
             elm_hoversel_expanded_get(window->view_menu);
   if (visible == window->dock_visible) return;
   window->dock_visible = visible;
   elm_layout_signal_emit(window->layout, visible ? "explore,dock,show" : "explore,dock,hide",
                          "explore");
}

static void
explore_dock_hover(void *data, Evas_Object *obj EINA_UNUSED,
                   const char *emission, const char *source EINA_UNUSED)
{
   Explore_Window *window = data;

   window->dock_hovered = !strcmp(emission, "mouse,in");
   explore_dock_update(window);
}

static void
explore_dock_focused(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   if (!window->dock_hovered || obj == window->panes[0].path_entry)
     window->dock_focused = obj;
   explore_dock_update(window);
}

static void
explore_dock_unfocused(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   if (window->dock_focused == obj) window->dock_focused = NULL;
   explore_dock_update(window);
}

static void
explore_dock_menu_dismissed(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_dock_update(data);
}

static void
explore_dock_bind(Explore_Window *window)
{
   Evas_Object *widgets[] = {
      window->back, window->forward, window->up, window->refresh_button, window->view_menu,
      window->search_button, window->transfers_button, window->panes[0].path_entry
   };
   unsigned int i;

   elm_layout_signal_callback_add(window->layout, "mouse,in", "dock.hit",
                                  explore_dock_hover, window);
   elm_layout_signal_callback_add(window->layout, "mouse,out", "dock.hit",
                                  explore_dock_hover, window);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(widgets); i++)
     {
        evas_object_smart_callback_add(widgets[i], "focused", explore_dock_focused, window);
        evas_object_smart_callback_add(widgets[i], "unfocused", explore_dock_unfocused, window);
     }
   evas_object_smart_callback_add(window->view_menu, "dismissed", explore_dock_menu_dismissed, window);
}

static double
explore_places_fraction(const Explore_Window *window)
{
   double left = elm_panes_content_left_size_get(window->browser);

   return elm_object_part_content_get(window->browser, "left") == window->places
          ? left : 1.0 - left;
}

static void
explore_places_position(Explore_Window *window)
{
   Eina_Bool right = elm_layout_data_get(window->layout, "places_on_right") != NULL;
   const char *places_part = right ? "right" : "left";
   double fraction = window->settings.places_percent / 100.0;

   if (elm_object_part_content_get(window->browser, places_part) == window->places)
     return;

   elm_object_part_content_unset(window->browser, "left");
   elm_object_part_content_unset(window->browser, "right");
   elm_panes_content_left_min_size_set(window->browser, ELM_SCALE_SIZE(right ? 180 : 86));
   elm_panes_content_right_min_size_set(window->browser, ELM_SCALE_SIZE(right ? 86 : 180));
   elm_object_part_content_set(window->browser, places_part, window->places);
   elm_object_part_content_set(window->browser, right ? "left" : "right", window->workspace);
   elm_panes_content_left_size_set(window->browser, right ? 1.0 - fraction : fraction);
}

static void
explore_theme_content(Explore_Window *window)
{
   Eina_Bool vertical = elm_layout_data_get(window->layout, "vertical_toolbar") != NULL;
   Eina_Bool spaced_toolbar = elm_layout_data_get(window->layout, "toolbar_button_size") != NULL;

   window->dock_visible = EINA_FALSE;
   window->dock_hovered = EINA_FALSE;
   window->dock_focused = NULL;
   explore_chrome_theme(window->win, window->layout, window->controls, window->theme);
   elm_box_horizontal_set(window->toolbar, !vertical);
   elm_box_align_set(window->toolbar, vertical ? 0.5 : 0.0, vertical ? 0.0 : 0.5);
   explore_toolbar_location(window);
   explore_view_surface_update(window);
   elm_object_part_content_set(window->layout, "explore.toolbar", window->toolbar);
   elm_object_part_content_set(window->layout, "explore.workspace", window->browser);
   /* Hoversels can load the toolkit theme before they join the window's widget tree. */
   elm_theme_flush(elm_object_theme_get(window->win));
   explore_theme_labels_update(window);
   elm_box_padding_set(window->toolbar,
                       spaced_toolbar ? ELM_SCALE_SIZE(3) :
                       window->widget_theme || elm_layout_data_get(window->layout, "efm_toolbar")
                       ? 0 : ELM_SCALE_SIZE(4), vertical ? ELM_SCALE_SIZE(3) : 0);
   evas_object_size_hint_min_set(window->win, MAX(640, ELM_SCALE_SIZE(455)),
                                  vertical ? MAX(360, ELM_SCALE_SIZE(350)) : 360);
   explore_toolbar_separator_theme(window, vertical);
   if (window->actions_menu)
     {
        evas_object_del(window->actions_menu);
        window->actions_menu = NULL;
     }
   explore_toolbar_icon(window, window->back, "back", _("Back"));
   explore_toolbar_icon(window, window->forward, "forward", _("Forward"));
   explore_toolbar_icon(window, window->up, "up", _("Parent folder"));
   explore_toolbar_icon(window, window->refresh_button, "refresh", _("Refresh"));
   explore_toolbar_state(window);
   explore_toolbar_actions_theme(window);
   explore_toolbar_icon(window, window->search_button, "search", _("Search this folder (Ctrl+F)"));
   explore_places_position(window);
   explore_places_theme(window);
   explore_toolbar_icon(window, window->transfers_button, "transfers", _("Transfers"));
   if (window->about_window)
     explore_chrome_dialog_theme(window->about_window, window->widget_theme, window->theme,
                                 "explore/about", NULL);
   explore_transfers_toolbar_update(window);
   explore_transfers_retheme(window);
   explore_find_retheme(window);
   elm_layout_part_cursor_set(window->browser, "bar", "sb_h_double_arrow");
   elm_layout_part_cursor_set(window->split, "bar", "sb_h_double_arrow");
}

static void
explore_theme_apply_browser(Explore_Window *window, const char *name, int theme)
{
   if (elm_layout_data_get(window->layout, "custom_chrome"))
     elm_object_part_content_unset(window->layout, "explore.controls");
   if (window->path_in_display)
     {
        elm_object_part_content_unset(window->layout, "explore.path");
        elm_box_pack_start(window->panes[0].box, window->panes[0].path_entry);
        window->path_in_display = EINA_FALSE;
     }
   elm_object_part_content_unset(window->layout, "explore.toolbar");
   elm_object_part_content_unset(window->layout, "explore.workspace");
   elm_object_part_content_unset(window->layout, "explore.status");
   if (explore_theme_set(window, name))
     {
        window->settings.theme = theme;
        explore_properties_theme_update(window);
        explore_theme_chooser_retheme(window);
     }
   else
     {
        elm_layout_file_set(window->layout, window->theme, "explore/window");
        explore_status_set(window, _("Could not load theme"));
     }
   explore_theme_content(window);
   explore_pane_render(&window->panes[0]);
   explore_pane_render(&window->panes[1]);
}

static void
explore_theme_apply(void *data)
{
   Explore_Window *window, *service, *browser;
   const Eina_List *node;
   const char *name;
   unsigned int theme;

   window = data;
   service = explore_service_window(window);
   name = window->pending_theme;
   window->theme_job = NULL;
   window->pending_theme = NULL;
   if (!name || !strcmp(name, explore_themes[window->settings.theme].name)) return;
   for (theme = 0; theme < EINA_C_ARRAY_LENGTH(explore_themes); theme++)
     if (!strcmp(name, explore_themes[theme].name)) break;
   if (theme == EINA_C_ARRAY_LENGTH(explore_themes)) return;
   if (service != window)
     {
        if (!explore_theme_set(service, name))
          {
             explore_status_set(window, _("Could not load theme"));
             return;
          }
        service->settings.theme = theme;
        EINA_LIST_FOREACH(service->windows, node, browser)
          explore_theme_apply_browser(browser, name, theme);
        explore_transfers_retheme(service);
     }
   else explore_theme_apply_browser(window, name, theme);
   explore_transfers_sync(service);
   explore_preferences_changed(window);
}

void
explore_theme_request(Explore_Window *window, const char *name)
{
   window->pending_theme = name;
   if (!window->theme_job) window->theme_job = ecore_job_add(explore_theme_apply, window);
}

static Evas_Object *
explore_menu_add(Explore_Window *window, Evas_Smart_Cb cb)
{
   Evas_Object *menu;

   menu = elm_hoversel_add(window->toolbar);

   elm_hoversel_hover_parent_set(menu, window->win);
   evas_object_size_hint_align_set(menu, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_smart_callback_add(menu, "selected", cb, window);
   elm_box_pack_end(window->toolbar, menu);
   evas_object_show(menu);
   return menu;
}

static void
explore_hidden_toggle(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Window *window;

   window = data;

   window->settings.hidden = !window->settings.hidden;
   explore_preferences_changed(window);
   explore_pane_render(&window->panes[0]);
   explore_pane_render(&window->panes[1]);
   explore_pane_status(window->active);
}

static void
explore_size_select(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Window *window;

   window = data;

   window->settings.icon_size[window->view] =
      elm_menu_item_index_get(event_info);
   if (window->view == EXPLORE_LIST) explore_places_theme(window);
   explore_preferences_changed(window);
   explore_pane_render(&window->panes[0]);
   if (window->view == EXPLORE_SPLIT) explore_pane_render(&window->panes[1]);
}

static void
explore_places_resized(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   int percent;

   window = data;
   percent = explore_places_fraction(window) * 100.0 + 0.5;

   if (percent <= 0 || percent >= 100 || percent == window->settings.places_percent) return;
   window->settings.places_percent = percent;
   explore_preferences_changed(window);
}

static void
explore_refresh(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;

   explore_pane_refresh(&window->panes[0]);
   if (window->view == EXPLORE_SPLIT) explore_pane_refresh(&window->panes[1]);
}

static Eina_Bool explore_window_open(Explore_Window *service, const char *path);

static void
explore_new_window(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   const char *path;

   window = data;
   path = window->active ? window->active->path : NULL;
   if (!path) path = eina_environment_home_get();
   if (window->service && !explore_window_open(window->service, path ? path : "/"))
     explore_status_set(window, _("Could not open a new window"));
}

static void
explore_search(void *data, Evas_Object *button EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_pane_filter_toggle(window->active);
}

static void
explore_search_names(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_find_show(data, EINA_FALSE);
}

static void
explore_search_contents(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_find_show(data, EINA_TRUE);
}

static void
explore_window_shortcut(void *data, Evas *canvas EINA_UNUSED,
                        Evas_Object *obj EINA_UNUSED, void *event)
{
   Explore_Window *window = data;
   Evas_Event_Key_Down *key = event;

   if (!evas_key_modifier_is_set(key->modifiers, "Control")) return;
   if (!strcasecmp(key->keyname, "f"))
     {
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        if (evas_key_modifier_is_set(key->modifiers, "Shift"))
          explore_find_show(window, EINA_TRUE);
        else
          explore_pane_filter_show(window->active);
     }
   else if (!strcasecmp(key->keyname, "n") && window->service &&
            !evas_key_modifier_is_set(key->modifiers, "Shift"))
     {
        key->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
        explore_new_window(window, NULL, NULL);
     }
}

static void
explore_toolbar_actions(void *data, Evas_Object *button, void *event EINA_UNUSED)
{
   Explore_Window *window = data;
   Evas_Object *menu;
   Elm_Object_Item *sizes;
   char size_label[80];
   int x, y, h;
   unsigned int i;

   if (window->actions_menu && evas_object_visible_get(window->actions_menu))
     {
        elm_menu_close(window->actions_menu);
        return;
     }
   if (window->actions_menu) evas_object_del(window->actions_menu);
   window->actions_menu = menu = elm_menu_add(window->win);
   if (!menu) return;
   if (window->widget_theme) elm_object_style_set(menu, "explore/context");
   elm_menu_parent_set(menu, window->layout);

   if (window->service)
     {
        explore_context_item(window, menu, "plus", _("New Window"), explore_new_window, window, EINA_TRUE);
        elm_menu_item_separator_add(menu, NULL);
     }
   explore_context_item(window, menu, "search", _("Find Files…"), explore_search_names, window, EINA_TRUE);
   explore_context_item(window, menu, "search", _("Find in Files…"), explore_search_contents, window, EINA_TRUE);
   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, window->settings.hidden ? "visible" : "hidden",
                        window->settings.hidden ? _("Hide Hidden Files") : _("Show Hidden Files"),
                        explore_hidden_toggle, window, EINA_TRUE);
   elm_menu_item_separator_add(menu, NULL);
   snprintf(size_label, sizeof(size_label), _("Icon Size: %s"),
            _(explore_size_labels[window->settings.icon_size[window->view]]));
   sizes = elm_menu_item_add(menu, NULL, NULL, size_label, NULL, NULL);
   if (sizes)
     {
        elm_object_item_part_content_set(sizes, NULL, explore_icon_add(window, menu, "size"));
        for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_size_labels); i++)
          elm_menu_item_add(menu, sizes, NULL, _(explore_size_labels[i]), explore_size_select, window);
     }
   explore_context_item(window, menu, "palette", _("Themes…"), explore_theme_chooser_open, window, EINA_TRUE);
   elm_menu_item_separator_add(menu, NULL);
   explore_context_item(window, menu, "about", _("About Explore"), explore_about_show, window, EINA_TRUE);

   evas_object_geometry_get(button, &x, &y, NULL, &h);
   elm_menu_move(menu, x, y + h);
   elm_menu_open(menu);
}

static void
explore_window_build(Explore_Window *window, const char *path)
{
   Elm_Object_Item *views[3];
   const char *home;
   Evas_Modifier_Mask control, shift;
   Eina_Bool shortcuts_bound;

   home = eina_environment_home_get();

   window->controls = explore_chrome_add(window->win, window->layout);
   window->toolbar = elm_box_add(window->layout);
   elm_box_horizontal_set(window->toolbar, EINA_TRUE);
   elm_box_align_set(window->toolbar, 0.0, 0.5);
   window->actions_button = explore_button_add(window->toolbar, NULL, explore_toolbar_actions, window);
   window->back = explore_button_add(window->toolbar, NULL, explore_back, window);
   window->forward = explore_button_add(window->toolbar, NULL, explore_forward, window);
   window->up = explore_button_add(window->toolbar, NULL, explore_up_go, window);
   window->refresh_button = explore_button_add(window->toolbar, NULL, explore_refresh, window);
   window->toolbar_spacer = evas_object_rectangle_add(evas_object_evas_get(window->toolbar));
   evas_object_color_set(window->toolbar_spacer, 0, 0, 0, 0);
   evas_object_pass_events_set(window->toolbar_spacer, EINA_TRUE);
   elm_box_pack_end(window->toolbar, window->toolbar_spacer);
   evas_object_show(window->toolbar_spacer);
   window->toolbar_separator = explore_toolbar_separator_add(window->toolbar);
   window->view_menu = explore_menu_add(window, explore_view_select);
   views[0] = elm_hoversel_item_add(window->view_menu, _("Split"), NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_SPLIT);
   views[1] = elm_hoversel_item_add(window->view_menu, _("List"), NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_LIST);
   views[2] = elm_hoversel_item_add(window->view_menu, _("Icons"), NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_ICONS);
   window->search_button = explore_button_add(window->toolbar, NULL, explore_search, window);
   window->transfers_button = explore_button_add(window->toolbar, NULL, explore_transfers_show, window);

   window->browser = elm_panes_add(window->layout);
   evas_object_smart_callback_add(window->browser, "unpress", explore_places_resized, window);
   elm_panes_content_left_min_size_set(window->browser, ELM_SCALE_SIZE(86));
   elm_panes_content_right_min_size_set(window->browser, ELM_SCALE_SIZE(180));
   elm_panes_content_left_size_set(window->browser, window->settings.places_percent / 100.0);
   elm_object_part_content_set(window->browser, "left", explore_places_add(window, window->browser));
   window->workspace = elm_box_add(window->browser);
   evas_object_size_hint_weight_set(window->workspace, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_object_part_content_set(window->browser, "right", window->workspace);
   evas_object_show(window->browser);
   window->split = elm_panes_add(window->workspace);
   evas_object_size_hint_weight_set(window->split, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(window->split, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_panes_content_left_size_set(window->split, 0.5);
   elm_box_pack_end(window->workspace, window->split);
   evas_object_show(window->split);
   window->status = elm_label_add(window->layout);
   explore_pane_init(window, &window->panes[0]);
   explore_pane_init(window, &window->panes[1]);
   elm_object_part_content_set(window->split, "left", window->panes[0].box);
   elm_object_part_content_set(window->split, "right", window->panes[1].box);
   window->active = &window->panes[0];
   control = evas_key_modifier_mask_get(evas_object_evas_get(window->win), "Control");
   shift = evas_key_modifier_mask_get(evas_object_evas_get(window->win), "Shift");
   shortcuts_bound = evas_object_key_grab(window->win, "f", control, shift, EINA_FALSE);
   shortcuts_bound |= evas_object_key_grab(window->win, "f", control | shift, 0, EINA_FALSE);
   shortcuts_bound |= evas_object_key_grab(window->win, "F", control | shift, 0, EINA_FALSE);
   if (window->service)
     shortcuts_bound |= evas_object_key_grab(window->win, "n", control, 0, EINA_FALSE);
   if (shortcuts_bound)
     evas_object_event_callback_add(window->win, EVAS_CALLBACK_KEY_DOWN, explore_window_shortcut, window);
   explore_navigation_update(window);
   explore_dock_bind(window);
   explore_theme_content(window);
   if (window->settings.view)
     explore_view_select(window, window->view_menu, views[window->settings.view]);
   explore_pane_go(&window->panes[1], home ? home : "/");
   explore_pane_go(window->active, path);
   evas_object_show(window->toolbar);
   evas_object_show(window->workspace);
}

static void
explore_preview_update(void *data)
{
   Explore_Window *window;
   unsigned int panes, i;

   window = data;
   panes = window->view == EXPLORE_SPLIT ? 2 : 1;

   for (i = 0; i < panes; i++)
     {
        Evas_Object *items;

        items = window->panes[i].items;

        if (!items) continue;
        if (window->view == EXPLORE_ICONS) elm_gengrid_realized_items_update(items);
        else elm_genlist_realized_items_update(items);
     }
   explore_properties_previews_update(window);
}

static void
explore_retired_windows_free(void *data EINA_UNUSED)
{
   retired_windows_job = NULL;
   while (retired_windows)
     {
        Explore_Window *window = retired_windows;
        unsigned int i;

        retired_windows = window->retired_next;
        /* Item callbacks can run after the window's delete callback. */
        for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
          explore_directory_free(window->panes[i].files);
        elm_genlist_item_class_free(window->list_class);
        elm_gengrid_item_class_free(window->grid_class);
        free(window->context_path);
        if (window->widget_theme) elm_theme_free(window->widget_theme);
        free(window->theme);
        free(window);
     }
}

static void
explore_window_deleted(void *data, Evas *evas EINA_UNUSED,
                       Evas_Object *obj, void *event_info EINA_UNUSED)
{
   Explore_Window *window;
   double width;
   unsigned int i;

   window = data;

   if (window->browser)
     {
        width = explore_places_fraction(window);

        if (width > 0.0 && width < 1.0) window->settings.places_percent = width * 100.0 + 0.5;
     }
   if (!elm_win_maximized_get(obj))
     evas_object_geometry_get(obj, NULL, NULL, &window->settings.width,
                              &window->settings.height);
   if (window->delete_dialog) evas_object_del(window->delete_dialog);
   explore_job_cancel(&window->delete_job);
   if (window->name_dialog) evas_object_del(window->name_dialog);
   explore_job_cancel(&window->name_job);
   explore_clipboard_close(window);
   explore_job_cancel(&window->favorite_job);
   explore_job_cancel(&window->settings_job);
   if (window->theme_chooser) evas_object_del(window->theme_chooser);
   if (window->about_window) evas_object_del(window->about_window);
   if (window->find_window) evas_object_del(window->find_window);
   if (window->theme_job) ecore_job_del(window->theme_job);
   if (window->theme_config_handler) ecore_event_handler_del(window->theme_config_handler);
   while (window->details)
     {
        Evas_Object *details;

        details = eina_list_data_get(window->details);

        window->details = eina_list_remove_list(window->details, window->details);
        evas_object_del(details);
     }
   window->win = NULL;
   if (!window->service)
     {
        explore_transfers_close(window);
        return;
     }
   explore_preferences_changed(window);
   window->service->windows = eina_list_remove(window->service->windows, window);
   window->service->status_window = eina_list_data_get(window->service->windows);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     explore_pane_clear(&window->panes[i]);
   explore_previews_free(window->previews);
   window->retired_next = retired_windows;
   retired_windows = window;
   if (!window->service->windows) elm_exit();
   else if (!retired_windows_job)
     retired_windows_job = ecore_job_add(explore_retired_windows_free, NULL);
}

static void
explore_window_close_request(void *data, Evas_Object *obj, void *event)
{
   Explore_Window *window;

   window = data;
   if (eina_list_count(window->service->windows) == 1)
     explore_transfers_request_close(data, obj, event);
   else if (window->name_job || window->delete_job || window->property_mutations)
     explore_status_set(window, _("Wait for the current file operation to finish before closing."));
   else evas_object_del(obj);
}

static Eina_Bool
explore_window_open(Explore_Window *service, const char *path)
{
   Explore_Window *window;

   if (service->exit_after_transfers || service->transfer_close_dialog) return EINA_FALSE;
   window = calloc(1, sizeof(*window));
   if (!window) return EINA_FALSE;
   window->service = service;
   window->settings = service->settings;
   window->settings.favorites = NULL;
   window->development = service->development;
   window->win = elm_win_add(NULL, "explore", ELM_WIN_BASIC);
   if (window->win) window->layout = elm_layout_add(window->win);
   if (!window->layout || !explore_theme_set(window, explore_themes[window->settings.theme].name))
     {
        if (window->win) evas_object_del(window->win);
        free(window);
        return EINA_FALSE;
     }
   service->windows = eina_list_append(service->windows, window);
   if (eina_list_last_data_get(service->windows) != window)
     {
        evas_object_del(window->win);
        if (window->widget_theme) elm_theme_free(window->widget_theme);
        free(window->theme);
        free(window);
        return EINA_FALSE;
     }
   service->status_window = window;
   elm_win_title_set(window->win, "Explore");
   evas_object_data_set(window->win, "explore.confirm.close", window);
   evas_object_smart_callback_add(window->win, "delete,request", explore_window_close_request, window);
   evas_object_event_callback_add(window->win, EVAS_CALLBACK_DEL, explore_window_deleted, window);
   window->theme_config_handler = ecore_event_handler_add(ELM_EVENT_CONFIG_ALL_CHANGED,
                                                         explore_theme_config_changed, window);
   explore_item_classes_init(window);
   explore_clipboard_bind(window);
   evas_object_size_hint_weight_set(window->layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(window->win, window->layout);
   window->previews = explore_previews_new(service->bin_dir, explore_preview_update, window);
   explore_window_build(window, path);
   explore_transfers_sync(window);
   evas_object_show(window->layout);
   evas_object_resize(window->win, window->settings.width, window->settings.height);
   evas_object_show(window->win);
   return EINA_TRUE;
}

/* An abstract Linux socket is released by the kernel even on an unclean exit.
 * The receiver checks the kernel-supplied UID before acting on a launch. */
static Eina_Bool
explore_instance_receive(void *data, Ecore_Fd_Handler *handler)
{
   char path[4096];
   union {
      struct cmsghdr alignment;
      char bytes[CMSG_SPACE(sizeof(struct ucred))];
   } control;
   struct sockaddr_un sender;
   struct iovec payload;
   struct msghdr message;
   struct cmsghdr *header;
   struct ucred credentials;
   ssize_t count;
   char opened;
   int fd;

   payload = (struct iovec){ path, sizeof(path) - 1 };
   message = (struct msghdr){ .msg_name = &sender, .msg_namelen = sizeof(sender),
                            .msg_iov = &payload, .msg_iovlen = 1,
                            .msg_control = control.bytes, .msg_controllen = sizeof(control.bytes) };
   fd = ecore_main_fd_handler_fd_get(handler);
   count = recvmsg(fd, &message, MSG_DONTWAIT);
   if (count <= 0 || message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) return ECORE_CALLBACK_RENEW;
   for (header = CMSG_FIRSTHDR(&message); header; header = CMSG_NXTHDR(&message, header))
     if (header->cmsg_level == SOL_SOCKET && header->cmsg_type == SCM_CREDENTIALS &&
         header->cmsg_len == CMSG_LEN(sizeof(credentials)))
       {
          memcpy(&credentials, CMSG_DATA(header), sizeof(credentials));
          if (credentials.uid == getuid())
            {
               path[count] = '\0';
               opened = explore_window_open(data, path);
               if (message.msg_namelen > sizeof(sender.sun_family))
                 sendto(fd, &opened, sizeof(opened), MSG_DONTWAIT,
                        (struct sockaddr *)&sender, message.msg_namelen);
            }
          break;
       }
   return ECORE_CALLBACK_RENEW;
}

static int
explore_instance_forward(int fd, const struct sockaddr_un *address, const char *path)
{
   struct pollfd response;
   char opened;

   if (connect(fd, (const struct sockaddr *)address, sizeof(*address)) < 0)
     return EXIT_FAILURE;
   if (send(fd, path, strlen(path), 0) < 0) return EXIT_FAILURE;
   response = (struct pollfd){ .fd = fd, .events = POLLIN };
   if (poll(&response, 1, 10000) <= 0) return EXIT_FAILURE;
   if (recv(fd, &opened, sizeof(opened), 0) != sizeof(opened)) return EXIT_FAILURE;
   return opened ? EXIT_SUCCESS : EXIT_FAILURE;
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   Explore_Window service, *window;
   struct sockaddr_un address;
   Ecore_Fd_Handler *receiver;
   char *cwd, *executable, *separator, *absolute;
   const char *path, *runtime;
   unsigned int runtime_hash;
   int socket_fd, pass_credentials, result;

   service = (Explore_Window){0};
   cwd = getcwd(NULL, 0);
   path = argc > 1 ? argv[1] : cwd ? cwd : "/";
   absolute = NULL;
   if (path[0] != '/' && strcmp(path, "trash:///"))
     {
        if (!cwd || asprintf(&absolute, "%s/%s", cwd, path) < 0)
          {
             free(cwd);
             return EXIT_FAILURE;
          }
        path = absolute;
     }

   executable = realpath("/proc/self/exe", NULL);
   service.bin_dir = EXPLORE_BIN_DIR;
   if (executable)
     {
        separator = strrchr(executable, '/');
        if (separator)
          {
             *separator = '\0';
             service.bin_dir = executable;
             service.development = !strcmp(executable, EXPLORE_BUILD_BIN_DIR);
          }
     }

   setlocale(LC_ALL, "");
#if EXPLORE_HAVE_GETTEXT
   bindtextdomain(EXPLORE_GETTEXT_DOMAIN,
                  EXPLORE_BUILD_CATALOGS && service.development ?
                  EXPLORE_BUILD_LOCALE_DIR : EXPLORE_LOCALE_DIR);
   bind_textdomain_codeset(EXPLORE_GETTEXT_DOMAIN, "UTF-8");
#endif

   address = (struct sockaddr_un){ .sun_family = AF_UNIX };
   runtime = getenv("XDG_RUNTIME_DIR");
   runtime_hash = 2166136261u;
   if (runtime)
     for (; *runtime; runtime++)
       runtime_hash = (runtime_hash ^ (unsigned char)*runtime) * 16777619u;
   snprintf(address.sun_path + 1, sizeof(address.sun_path) - 1, "org.enlightenment.explore.%lu.%08x",
            (unsigned long)getuid(), runtime_hash);
   result = EXIT_FAILURE;
   pass_credentials = 1;
   socket_fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
   if (socket_fd < 0) goto done;
   if (setsockopt(socket_fd, SOL_SOCKET, SO_PASSCRED, &pass_credentials, sizeof(pass_credentials)) < 0)
     goto close_socket;
   if (bind(socket_fd, (struct sockaddr *)&address, sizeof(address)) < 0)
     {
        if (errno == EADDRINUSE) result = explore_instance_forward(socket_fd, &address, path);
        goto close_socket;
     }

   explore_settings_load(&service.settings);
   elm_config_focus_autoscroll_mode_set(ELM_FOCUS_AUTOSCROLL_MODE_NONE);
   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_NONE);
   service.win = elm_win_add(NULL, "explore-service", ELM_WIN_BASIC);
   if (service.win) service.layout = elm_layout_add(service.win);
   if (service.layout && !explore_theme_set(&service, explore_themes[service.settings.theme].name))
     {
        service.settings.theme = 0;
        explore_theme_set(&service, explore_themes[0].name);
     }
   receiver = ecore_main_fd_handler_add(socket_fd, ECORE_FD_READ, explore_instance_receive,
                                        &service, NULL, NULL);
   if (receiver && service.theme && explore_window_open(&service, path))
     {
        explore_transfers_show_recovery(service.status_window);
        elm_run();
        ecore_main_fd_handler_del(receiver);
        receiver = NULL;
        while (service.windows)
          {
             window = eina_list_data_get(service.windows);
             evas_object_del(window->win);
          }
        explore_transfers_close(&service);
        explore_job_cancel(&service.settings_job);
        explore_jobs_drain();
        if (retired_windows_job) ecore_job_del(retired_windows_job);
        explore_retired_windows_free(NULL);
        if (!explore_settings_save(&service.settings))
          fprintf(stderr, _("Explore: could not save settings\n"));
        result = EXIT_SUCCESS;
     }
   if (receiver) ecore_main_fd_handler_del(receiver);
   if (service.win) evas_object_del(service.win);
   if (service.widget_theme) elm_theme_free(service.widget_theme);
   free(service.theme);
   explore_settings_clear(&service.settings);
close_socket:
   close(socket_fd);
done:
   free(executable);
   if (result != EXIT_SUCCESS) fprintf(stderr, _("Explore: could not open a window\n"));
   free(absolute);
   free(cwd);
   return result;
}
ELM_MAIN()
