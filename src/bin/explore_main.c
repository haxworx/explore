#define _GNU_SOURCE
#include <Elementary.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "explore_config.h"
#include "explore_chrome.h"
#include "explore_window.h"
#include "explore_properties.h"
#include "explore_places.h"
#include "explore_clipboard.h"

static const char *explore_themes[] = { "default", "midnight", "atelier" };
static const char *explore_theme_labels[] = { "Default", "Midnight", "Atelier" };

Evas_Object *
explore_icon_add(Explore_Window *window, Evas_Object *parent, const char *name)
{
   Evas_Object *icon = elm_icon_add(parent);
   char group[64];

   snprintf(group, sizeof(group), "explore/icon/%s", name);
   if (!window->theme || !elm_image_file_set(icon, window->theme, group))
     elm_icon_standard_set(icon, !strcmp(name, "file") ? "text-x-generic" :
                                 !strcmp(name, "up") ? "go-up" :
                                 !strcmp(name, "home") ? "go-home" : "folder");
   evas_object_size_hint_min_set(icon, 20, 20);
   return icon;
}

void
explore_status_set(Explore_Window *window, const char *message)
{
   char *markup = elm_entry_utf8_to_markup(message);

   elm_object_text_set(window->status, markup);
   free(markup);
}

static void
explore_preferences_written(void *owner, void *data)
{
   Explore_Window *window = owner;
   Explore_Settings_Write *write = data;

   if (!write->saved) fprintf(stderr, "Explore: could not save settings\n");
   if (window->settings_dirty) explore_preferences_changed(window);
}

void
explore_preferences_changed(Explore_Window *window)
{
   Explore_Settings_Write *write;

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
   Evas_Object *button = elm_button_add(box);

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
   Explore_Pane *pane = window->active;
   Eina_List *current;

   if (!pane) return;
   current = pane->history_current;
   elm_object_disabled_set(window->back, !current || !eina_list_prev(current));
   elm_object_disabled_set(window->forward, !current || !eina_list_next(current));
   elm_object_disabled_set(window->up, !pane->path || !strcmp(pane->path, "/"));
}

static void
explore_back(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_pane_history_go(window->active, EINA_FALSE);
}

static void
explore_forward(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_pane_history_go(window->active, EINA_TRUE);
}

static void
explore_home_go(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Window *window = data;
   const char *home = eina_environment_home_get();

   explore_pane_go(window->active, home ? home : "/");
}

static void
explore_up_go(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Explore_Window *window = data;
   char *path;

   if (window->active->path && asprintf(&path, "%s/..", window->active->path) >= 0)
     {
        explore_pane_go(window->active, path);
        free(path);
     }
}

static const char *explore_size_labels[] = { "Small", "Medium", "Large" };

static void
explore_toolbar_icon(Explore_Window *window, Evas_Object *button,
                      const char *icon, const char *hint)
{
   elm_object_content_set(button, explore_icon_add(window, button, icon));
   efl_gfx_hint_size_min_set(button, EINA_SIZE2D(ELM_SCALE_SIZE(28), ELM_SCALE_SIZE(25)));
   elm_object_tooltip_text_set(button, hint);
   elm_object_access_info_set(button, hint);
}

static void
explore_toolbar_state(Explore_Window *window)
{
   static const char *views[] = { "split", "list", "grid" };
   static const char *labels[] = { "Split", "List", "Icons" };
   char hint[80];

   snprintf(hint, sizeof(hint), "View: %s", labels[window->view]);
   explore_toolbar_icon(window, window->view_menu, views[window->view], hint);
   snprintf(hint, sizeof(hint), "Icon size: %s",
            explore_size_labels[window->settings.icon_size[window->view]]);
   explore_toolbar_icon(window, window->size_menu, "size", hint);
   snprintf(hint, sizeof(hint), "Theme: %s", explore_theme_labels[window->settings.theme]);
   explore_toolbar_icon(window, window->theme_menu, "palette", hint);
   explore_toolbar_icon(window, window->hidden_button, window->settings.hidden ? "visible" : "hidden",
                        window->settings.hidden ? "Hide hidden files" : "Show hidden files");
}

static void
explore_view_select(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Window *window = data;
   Explore_View view = (Explore_View)(uintptr_t)elm_object_item_data_get(event_info);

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
   const char *dirs[] = { getenv("EXPLORE_THEME_DIR"),
                          window->development ? EXPLORE_BUILD_THEME_DIR : EXPLORE_THEME_DIR };
   char *path;

   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(dirs); i++)
     {
        if (!dirs[i] || asprintf(&path, "%s/%s/explore_%s.edj", dirs[i], name, name) < 0) continue;
        if (elm_layout_file_set(window->layout, path, "explore/window"))
          {
             explore_chrome_palette_set(window->layout, !strcmp(name, explore_themes[0]));
             if (strcmp(name, explore_themes[0])) elm_theme_overlay_add(NULL, path);
             if (window->theme && window->settings.theme)
               elm_theme_overlay_del(NULL, window->theme);
             free(window->theme);
             window->theme = path;
             return EINA_TRUE;
          }
        free(path);
     }
   return EINA_FALSE;
}

static void
explore_theme_content(Explore_Window *window)
{
   explore_chrome_theme(window->win, window->layout, window->controls, window->theme);
   elm_object_part_content_set(window->layout, "explore.toolbar", window->toolbar);
   elm_object_part_content_set(window->layout, "explore.workspace", window->browser);
   elm_object_part_content_set(window->layout, "explore.status", window->status);
   explore_toolbar_icon(window, window->back, "back", "Back");
   explore_toolbar_icon(window, window->forward, "forward", "Forward");
   explore_toolbar_icon(window, window->up, "up", "Parent folder");
   explore_toolbar_icon(window, window->home, "home", "Home folder");
   explore_toolbar_icon(window, window->refresh, "refresh", "Refresh folders");
   explore_toolbar_state(window);
   explore_places_theme(window);
   elm_layout_part_cursor_set(window->browser, "bar", "sb_h_double_arrow");
   elm_layout_part_cursor_set(window->split, "bar", "sb_h_double_arrow");
}

static void
explore_theme_apply(void *data)
{
   Explore_Window *window = data;
   const char *name = window->pending_theme;

   window->theme_job = NULL;
   window->pending_theme = NULL;
   if (!name || !strcmp(name, explore_themes[window->settings.theme])) return;
   elm_object_part_content_unset(window->layout, "explore.controls");
   elm_object_part_content_unset(window->layout, "explore.toolbar");
   elm_object_part_content_unset(window->layout, "explore.workspace");
   elm_object_part_content_unset(window->layout, "explore.status");
   if (explore_theme_set(window, name))
     {
        for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(explore_themes); i++)
          if (!strcmp(name, explore_themes[i])) window->settings.theme = i;
        explore_properties_theme_update(window);
        explore_preferences_changed(window);
     }
   else
     {
        elm_layout_file_set(window->layout, window->theme, "explore/window");
        explore_status_set(window, "Could not load theme");
     }
   explore_theme_content(window);
   explore_pane_render(&window->panes[0]);
   explore_pane_render(&window->panes[1]);
}

static void
explore_theme_dismissed(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   if (window->pending_theme && !window->theme_job)
     window->theme_job = ecore_job_add(explore_theme_apply, window);
}

static void
explore_theme_select(void *data, Evas_Object *obj, void *event_info)
{
   Explore_Window *window = data;

   window->pending_theme = elm_object_item_data_get(event_info);
   if (!elm_hoversel_expanded_get(obj)) explore_theme_dismissed(window, obj, NULL);
}

static Evas_Object *
explore_menu_add(Explore_Window *window, Evas_Smart_Cb cb)
{
   Evas_Object *menu = elm_hoversel_add(window->toolbar);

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
   Explore_Window *window = data;

   window->settings.hidden = !window->settings.hidden;
   explore_preferences_changed(window);
   explore_toolbar_state(window);
   explore_pane_render(&window->panes[0]);
   explore_pane_render(&window->panes[1]);
   explore_pane_status(window->active);
}

static void
explore_size_select(void *data, Evas_Object *obj EINA_UNUSED, void *event_info)
{
   Explore_Window *window = data;

   window->settings.icon_size[window->view] =
      (int)(uintptr_t)elm_object_item_data_get(event_info);
   explore_preferences_changed(window);
   explore_toolbar_state(window);
   explore_pane_render(&window->panes[0]);
   if (window->view == EXPLORE_SPLIT) explore_pane_render(&window->panes[1]);
}

static void
explore_places_resized(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window = data;
   int percent = elm_panes_content_left_size_get(obj) * 100.0 + 0.5;

   if (percent <= 0 || percent >= 100 || percent == window->settings.places_percent) return;
   window->settings.places_percent = percent;
   explore_preferences_changed(window);
}

static void
explore_refresh(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;

   explore_pane_refresh(&window->panes[0]);
   if (window->view == EXPLORE_SPLIT) explore_pane_refresh(&window->panes[1]);
}

static void
explore_window_build(Explore_Window *window, const char *path)
{
   Elm_Object_Item *views[3];
   const char *home = eina_environment_home_get();

   window->controls = explore_chrome_add(window->win, window->layout);
   window->toolbar = elm_box_add(window->layout);
   elm_box_horizontal_set(window->toolbar, EINA_TRUE);
   elm_box_align_set(window->toolbar, 0.0, 0.5);
   elm_box_padding_set(window->toolbar, 4, 0);
   window->back = explore_button_add(window->toolbar, NULL, explore_back, window);
   window->forward = explore_button_add(window->toolbar, NULL, explore_forward, window);
   window->up = explore_button_add(window->toolbar, NULL, explore_up_go, window);
   window->home = explore_button_add(window->toolbar, NULL, explore_home_go, window);
   window->refresh = explore_button_add(window->toolbar, NULL, explore_refresh, window);
   Evas_Object *gap = evas_object_rectangle_add(evas_object_evas_get(window->toolbar));
   evas_object_color_set(gap, 0, 0, 0, 0);
   evas_object_size_hint_min_set(gap, ELM_SCALE_SIZE(7), 0);
   elm_box_pack_end(window->toolbar, gap);
   window->view_menu = explore_menu_add(window, explore_view_select);
   views[0] = elm_hoversel_item_add(window->view_menu, "Split", NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_SPLIT);
   views[1] = elm_hoversel_item_add(window->view_menu, "List", NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_LIST);
   views[2] = elm_hoversel_item_add(window->view_menu, "Icons", NULL, ELM_ICON_NONE, NULL, (void *)EXPLORE_ICONS);
   window->theme_menu = explore_menu_add(window, explore_theme_select);
   evas_object_smart_callback_add(window->theme_menu, "dismissed", explore_theme_dismissed, window);
   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(explore_themes); i++)
     elm_hoversel_item_add(window->theme_menu, explore_theme_labels[i], NULL, ELM_ICON_NONE,
                           NULL, explore_themes[i]);
   window->size_menu = explore_menu_add(window, explore_size_select);
   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(explore_size_labels); i++)
     elm_hoversel_item_add(window->size_menu, explore_size_labels[i], NULL, ELM_ICON_NONE,
                           NULL, (void *)(uintptr_t)i);
   window->hidden_button = explore_button_add(window->toolbar, NULL, explore_hidden_toggle, window);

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
   explore_navigation_update(window);
   explore_theme_content(window);
   if (window->settings.view)
     explore_view_select(window, window->view_menu, views[window->settings.view]);
   explore_pane_go(&window->panes[1], home ? home : "/");
   explore_pane_go(window->active, path);
   evas_object_show(window->toolbar);
   evas_object_show(window->workspace);
   evas_object_show(window->status);
}

static void
explore_preview_update(void *data)
{
   Explore_Window *window = data;

   unsigned int panes = window->view == EXPLORE_SPLIT ? 2 : 1;

   for (unsigned int i = 0; i < panes; i++)
     {
        Evas_Object *items = window->panes[i].items;

        if (!items) continue;
        if (window->view == EXPLORE_ICONS) elm_gengrid_realized_items_update(items);
        else elm_genlist_realized_items_update(items);
     }
   explore_properties_previews_update(window);
}

static void
explore_window_deleted(void *data, Evas *evas EINA_UNUSED,
                       Evas_Object *obj, void *event_info EINA_UNUSED)
{
   Explore_Window *window = data;

   if (window->browser)
     {
        double width = elm_panes_content_left_size_get(window->browser);

        if (width > 0.0 && width < 1.0) window->settings.places_percent = width * 100.0 + 0.5;
     }
   if (!elm_win_maximized_get(obj))
     evas_object_geometry_get(obj, NULL, NULL, &window->settings.width,
                              &window->settings.height);
   if (window->delete_dialog) evas_object_del(window->delete_dialog);
   explore_job_cancel(&window->delete_job);
   explore_clipboard_close(window);
   explore_job_cancel(&window->favorite_job);
   explore_job_cancel(&window->settings_job);
   if (window->theme_job) ecore_job_del(window->theme_job);
   while (window->details)
     {
        Evas_Object *details = eina_list_data_get(window->details);

        window->details = eina_list_remove_list(window->details, window->details);
        evas_object_del(details);
     }
   window->win = NULL;
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   Explore_Window window = {0};
   char *cwd = getcwd(NULL, 0);
   char *executable = realpath("/proc/self/exe", NULL);
   const char *bin_dir = EXPLORE_BIN_DIR;

   if (!executable) executable = realpath(argv[0], NULL);
   if (executable)
     {
        char *separator = strrchr(executable, '/');

        if (separator)
          {
             *separator = '\0';
             bin_dir = executable;
             window.development = !strcmp(bin_dir, EXPLORE_BUILD_BIN_DIR);
          }
     }

   explore_settings_load(&window.settings);
   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);
   window.win = elm_win_add(NULL, "explore", ELM_WIN_BASIC);
   if (!window.win)
     {
        explore_settings_clear(&window.settings);
        free(executable);
        free(cwd);
        return EXIT_FAILURE;
     }
   elm_win_title_set(window.win, "Explore");
   elm_win_autodel_set(window.win, EINA_TRUE);
   evas_object_event_callback_add(window.win, EVAS_CALLBACK_DEL,
                                  explore_window_deleted, &window);
   window.layout = elm_layout_add(window.win);
   if (!explore_theme_set(&window, explore_themes[window.settings.theme]))
     {
        window.settings.theme = 0;
        explore_theme_set(&window, explore_themes[0]);
     }
   if (!window.theme)
     {
        fprintf(stderr, "Explore: could not load the default theme\n");
        evas_object_del(window.win);
        explore_settings_clear(&window.settings);
        free(executable);
        free(cwd);
        return EXIT_FAILURE;
     }

   explore_item_classes_init(&window);
   explore_clipboard_bind(&window);

   evas_object_size_hint_weight_set(window.layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(window.win, window.layout);
   window.previews = explore_previews_new(bin_dir, explore_preview_update, &window);
   free(executable);
   explore_window_build(&window, argc > 1 ? argv[1] : cwd ? cwd : "/");
   free(cwd);
   evas_object_show(window.layout);
   evas_object_size_hint_min_set(window.win, MAX(640, ELM_SCALE_SIZE(455)), 360);
   evas_object_resize(window.win, window.settings.width, window.settings.height);
   evas_object_show(window.win);
   elm_run();
   if (window.win) evas_object_del(window.win);

   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(window.panes); i++)
     explore_pane_clear(&window.panes[i]);
   explore_jobs_drain();
   explore_previews_free(window.previews);
   elm_genlist_item_class_free(window.list_class);
   elm_gengrid_item_class_free(window.grid_class);
   if (!explore_settings_save(&window.settings))
     fprintf(stderr, "Explore: could not save settings\n");
   explore_settings_clear(&window.settings);
   free(window.context_path);
   if (window.settings.theme) elm_theme_overlay_del(NULL, window.theme);
   free(window.theme);
   return EXIT_SUCCESS;
}
ELM_MAIN()
