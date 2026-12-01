#define _GNU_SOURCE
#include "explore_themes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "explore_config.h"
#include "explore_chrome.h"
#include "explore_i18n.h"

const Explore_Theme explore_themes[EXPLORE_THEME_COUNT] = {
   { "default", N_("Default") },
   { "midnight", "Midnight" },
   { "atelier", "Atelier" },
   { "metallo", "Metallo" },
   { "rephormed", "Rephormed" },
   { "silver-surfer", "Silver Surfer" },
   { "photon", "Photon" },
   { "observatory", "Observatory" },
   { "crazy-lab", "Crazy Lab" },
   { "valve", "Valve" },
   { "matrix", "Matrix" },
   { "tape-deck", "Tape Deck" },
   { "steampunk", "Steampunk" },
   { "wooden-crt", "Wooden CRT" },
   { "afterhours", "Afterhours" },
};

typedef struct
{
   Explore_Window *owner;
   Evas_Object *window, *list, *panel, *display, *preview, *message, *footer, *buttons, *apply;
   const Explore_Theme *selected;
} Explore_Theme_Chooser;

char *
explore_theme_path(const Explore_Window *window, const char *name)
{
   const char *dirs[] = {
      getenv("EXPLORE_THEME_DIR"),
      window->development ? EXPLORE_BUILD_THEME_DIR : EXPLORE_THEME_DIR
   };
   Eina_Bool stock = !strcmp(name, explore_themes[0].name);
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(dirs); i++)
     {
        char *path;

        if (!dirs[i] || asprintf(&path, "%s/%s/explore_%s.edj", dirs[i], name, name) < 0)
          continue;
        if (edje_file_group_exists(path, "explore/window") &&
            edje_file_group_exists(path, "explore/transfers") &&
            edje_file_group_exists(path, "explore/selection_marquee") &&
            edje_file_group_exists(path, "explore/selection_outline") &&
            (stock || (edje_file_group_exists(path, "elm/gengrid/item/explore/default") &&
                       edje_file_group_exists(path, "elm/genlist/item/explore/default"))))
          return path;
        free(path);
     }
   return NULL;
}

static void
explore_theme_pack(Evas_Object *box, Evas_Object *child, double weight_x, double weight_y)
{
   evas_object_size_hint_weight_set(child, weight_x, weight_y);
   evas_object_size_hint_align_set(child, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(box, child);
   evas_object_show(child);
}

static void
explore_theme_preview(Explore_Theme_Chooser *chooser, const Explore_Theme *theme)
{
   char *path = explore_theme_path(chooser->owner, theme->name);
   Eina_Bool available;
   Evas_Object *display;

   /* Finish drawing the old preview before Edje releases its artwork. */
   evas_sync(evas_object_evas_get(chooser->preview));
   available = path && elm_layout_file_set(chooser->preview, path, "explore/theme_preview");
   display = available ? chooser->preview : chooser->message;

   free(path);
   chooser->selected = available ? theme : NULL;
   elm_object_disabled_set(chooser->apply,
                           !available || theme == &explore_themes[chooser->owner->settings.theme]);

   if (available)
     {
        elm_layout_text_set(chooser->preview, "path", _("Home / Projects"));
        elm_layout_text_set(chooser->preview, "folder.text", _("Documents"));
        if (edje_object_part_exists(elm_layout_edje_get(chooser->preview), "places.label"))
          {
             elm_layout_text_set(chooser->preview, "places.label", _("Places"));
             elm_layout_text_set(chooser->preview, "home.label", _("Home"));
             elm_layout_text_set(chooser->preview, "favorites.label", _("Favorites"));
             elm_layout_text_set(chooser->preview, "project.label", _("Projects"));
          }
        elm_layout_text_set(chooser->preview, "status",
                            eina_slstr_printf(P_("%u item", "%u items", 3), 3u));
        elm_layout_signal_emit(chooser->preview, "explore,preview", "explore");
     }
   if (display == chooser->display) return;
   if (chooser->display)
     {
        elm_table_unpack(chooser->panel, chooser->display);
        evas_object_hide(chooser->display);
     }
   chooser->display = display;
   evas_object_size_hint_weight_set(display, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(display, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_table_pack(chooser->panel, display, 0, 0, 1, 1);
   evas_object_show(display);
}

static void
explore_theme_choice(void *data, Evas_Object *list, void *event)
{
   Explore_Theme_Chooser *chooser = evas_object_data_get(list, "explore.theme_chooser");

   if (event) explore_theme_preview(chooser, data);
}

static char *
explore_theme_item_text(void *data, Evas_Object *list EINA_UNUSED, const char *part)
{
   const Explore_Theme *theme = data;

   return !strcmp(part, "elm.text") ? strdup(_(theme->label)) : NULL;
}

static Evas_Object *
explore_theme_item_icon(void *data, Evas_Object *list, const char *part)
{
   Explore_Theme_Chooser *chooser = evas_object_data_get(list, "explore.theme_chooser");
   const Explore_Theme *theme = data;
   Evas_Object *icon;
   char *path;
   int size;

   if (strcmp(part, "elm.swallow.icon")) return NULL;
   path = explore_theme_path(chooser->owner, theme->name);
   icon = elm_image_add(list);
   if (icon && !(path && elm_image_file_set(icon, path, "explore/theme_icon")))
     {
        evas_object_del(icon);
        icon = explore_icon_add(chooser->owner, list, "palette");
     }
   free(path);
   if (!icon) return NULL;

   size = explore_list_icon_size(chooser->owner, EXPLORE_LIST);
   evas_object_size_hint_min_set(icon, size, size);
   evas_object_size_hint_max_set(icon, size, size);
   return icon;
}

static int
explore_theme_title_compare(const void *a, const void *b)
{
   const Explore_Theme *const *left = a;
   const Explore_Theme *const *right = b;

   return strcoll(_((*left)->label), _((*right)->label));
}

static void
explore_theme_chooser_items(Explore_Theme_Chooser *chooser)
{
   Explore_Window *owner = chooser->owner;
   Elm_Genlist_Item_Class *style = elm_genlist_item_class_new();
   Elm_Object_Item *current = NULL;
   const Explore_Theme *ordered[EXPLORE_THEME_COUNT];
   const Explore_Theme *selected = chooser->selected ? chooser->selected :
                                                       &explore_themes[owner->settings.theme];
   Eina_Bool custom = elm_layout_data_get(owner->layout, "retro_artwork") != NULL;
   unsigned int i;

   if (!style) return;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(ordered); i++)
     ordered[i] = &explore_themes[i];
   qsort(ordered, EINA_C_ARRAY_LENGTH(ordered), sizeof(ordered[0]),
         explore_theme_title_compare);
   style->item_style = explore_list_item_style(owner);
   style->func.text_get = explore_theme_item_text;
   style->func.content_get = explore_theme_item_icon;
   elm_genlist_clear(chooser->list);
   elm_object_style_set(chooser->list, custom ? "explore/rails" : "default");
   for (i = 0; i < EINA_C_ARRAY_LENGTH(ordered); i++)
     {
        const Explore_Theme *theme = ordered[i];
        Elm_Object_Item *item = elm_genlist_item_append(chooser->list, style, theme, NULL,
                                                         ELM_GENLIST_ITEM_NONE,
                                                         explore_theme_choice, theme);
        if (theme == selected) current = item;
     }
   elm_genlist_item_class_free(style);
   if (current)
     {
        elm_genlist_item_selected_set(current, EINA_TRUE);
        elm_genlist_item_show(current, ELM_GENLIST_ITEM_SCROLLTO_IN);
     }
   else explore_theme_preview(chooser, selected);
}

static void
explore_theme_chooser_deleted(void *data, Evas *canvas EINA_UNUSED,
                             Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Theme_Chooser *chooser = data;

   chooser->owner->theme_chooser = NULL;
   free(chooser);
}

static void
explore_theme_chooser_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static void
explore_theme_chooser_apply(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Theme_Chooser *chooser = data;

   if (!chooser->selected) return;
   explore_theme_request(chooser->owner, chooser->selected->name);
   evas_object_del(chooser->window);
}

static void
explore_theme_chooser_button(Evas_Object *row, Evas_Object **out, const char *label,
                             Evas_Smart_Cb callback, void *data)
{
   Evas_Object *button = elm_button_add(row);

   elm_object_text_set(button, label);
   evas_object_smart_callback_add(button, "clicked", callback, data);
   explore_theme_pack(row, button, 0, 0);
   if (out) *out = button;
}

static void
explore_theme_chooser_footer(Explore_Theme_Chooser *chooser)
{
   elm_layout_content_unset(chooser->footer, "explore.buttons");
   elm_layout_file_set(chooser->footer, chooser->owner->theme, "explore/chooser_footer");
   elm_layout_content_set(chooser->footer, "explore.buttons", chooser->buttons);
}

void
explore_theme_chooser_retheme(Explore_Window *owner)
{
   Explore_Theme_Chooser *chooser;

   if (!owner->theme_chooser) return;
   chooser = evas_object_data_get(owner->theme_chooser, "explore.theme_chooser");
   explore_chrome_dialog_theme(owner->theme_chooser, owner->widget_theme, owner->theme,
                               "explore/details", NULL);
   if (chooser)
     {
        explore_theme_chooser_footer(chooser);
        explore_theme_chooser_items(chooser);
     }
}

static void
explore_theme_chooser_resize(void *data EINA_UNUSED, Evas *canvas EINA_UNUSED,
                            Evas_Object *window, void *event EINA_UNUSED)
{
   Evas_Coord width, height, min_width, min_height;

   evas_object_geometry_get(window, NULL, NULL, &width, &height);
   evas_object_size_hint_min_get(window, &min_width, &min_height);
   if (width < min_width || height < min_height)
     evas_object_resize(window, MAX(width, min_width), MAX(height, min_height));
}

void
explore_theme_chooser_open(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *owner = data;
   Explore_Theme_Chooser *chooser;
   Evas_Object *window, *box, *body, *sidebar, *width_guide, *preview_guide, *list, *buttons;
   int sidebar_width;

   if (owner->theme_chooser)
     {
        elm_win_raise(owner->theme_chooser);
        elm_win_activate(owner->theme_chooser);
        return;
     }
   chooser = calloc(1, sizeof(*chooser));
   if (!chooser) return;
   window = elm_win_add(owner->win, "explore-themes", ELM_WIN_DIALOG_BASIC);
   if (!window)
     {
        free(chooser);
        return;
     }
   chooser->owner = owner;
   chooser->window = window;
   owner->theme_chooser = window;
   evas_object_data_set(window, "explore.theme_chooser", chooser);
   evas_object_event_callback_add(window, EVAS_CALLBACK_DEL, explore_theme_chooser_deleted, chooser);
   elm_win_title_set(window, _("Explore Themes"));
   elm_win_autodel_set(window, EINA_TRUE);
   elm_win_focus_highlight_enabled_set(window, EINA_TRUE);

   box = elm_box_add(window);
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(8));
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   explore_chrome_dialog_theme(window, owner->widget_theme, owner->theme,
                               "explore/details", box);
   evas_object_show(box);

   body = elm_box_add(box);
   elm_box_horizontal_set(body, EINA_TRUE);
   elm_box_padding_set(body, ELM_SCALE_SIZE(8), 0);
   explore_theme_pack(box, body, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   sidebar = elm_box_add(body);
   explore_theme_pack(body, sidebar, 0, EVAS_HINT_EXPAND);
   width_guide = evas_object_rectangle_add(evas_object_evas_get(sidebar));
   evas_object_color_set(width_guide, 0, 0, 0, 0);
   evas_object_pass_events_set(width_guide, EINA_TRUE);
   sidebar_width = ELM_SCALE_SIZE(128) + explore_list_icon_size(owner, EXPLORE_LIST);
   evas_object_size_hint_min_set(width_guide, sidebar_width, 0);
   explore_theme_pack(sidebar, width_guide, EVAS_HINT_EXPAND, 0);

   list = elm_genlist_add(sidebar);
   chooser->list = list;
   elm_genlist_mode_set(list, ELM_LIST_LIMIT);
   evas_object_data_set(list, "explore.theme_chooser", chooser);
   explore_theme_pack(sidebar, list, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);

   chooser->panel = elm_table_add(body);
   explore_theme_pack(body, chooser->panel, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   preview_guide = evas_object_rectangle_add(evas_object_evas_get(chooser->panel));
   evas_object_color_set(preview_guide, 0, 0, 0, 0);
   evas_object_pass_events_set(preview_guide, EINA_TRUE);
   evas_object_size_hint_min_set(preview_guide, ELM_SCALE_SIZE(360), ELM_SCALE_SIZE(280));
   elm_table_pack(chooser->panel, preview_guide, 0, 0, 1, 1);
   evas_object_show(preview_guide);
   chooser->preview = elm_layout_add(chooser->panel);
   chooser->message = elm_label_add(chooser->panel);
   elm_object_text_set(chooser->message, _("Preview unavailable"));

   chooser->footer = elm_layout_add(box);
   explore_theme_pack(box, chooser->footer, EVAS_HINT_EXPAND, 0);
   buttons = elm_box_add(chooser->footer);
   chooser->buttons = buttons;
   elm_box_horizontal_set(buttons, EINA_TRUE);
   elm_box_align_set(buttons, 1, .5);
   elm_box_padding_set(buttons, ELM_SCALE_SIZE(5), 0);
   evas_object_show(buttons);
   explore_theme_chooser_footer(chooser);
   explore_theme_chooser_button(buttons, NULL, _("Close"), explore_theme_chooser_close, window);
   explore_theme_chooser_button(buttons, &chooser->apply, _("Apply Theme"), explore_theme_chooser_apply, chooser);

   explore_theme_chooser_items(chooser);
   /* Leave room for the theme list, dialog chrome, and footer outside the preview. */
   evas_object_size_hint_min_set(window, sidebar_width + ELM_SCALE_SIZE(420),
                                 ELM_SCALE_SIZE(420));
   evas_object_event_callback_add(window, EVAS_CALLBACK_RESIZE,
                                  explore_theme_chooser_resize, NULL);
   evas_object_resize(window, sidebar_width + ELM_SCALE_SIZE(480), ELM_SCALE_SIZE(465));
   elm_win_center(window, EINA_TRUE, EINA_TRUE);
   evas_object_show(window);
   elm_object_focus_set(list, EINA_TRUE);
}
