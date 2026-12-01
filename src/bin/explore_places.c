#define _GNU_SOURCE
#include "explore_places.h"
#include "explore_file_ops.h"
#include "explore_clipboard.h"

#include <Efreet.h>
#include <stdlib.h>
#include <string.h>
#include "explore_i18n.h"

typedef struct
{
   Explore_Window *window;
   char *label, *path;
   const char *icon;
   Eina_Bool favorite;
} Explore_Place;

const char *
explore_place_directory_get(Elm_Object_Item *item)
{
   const Explore_Place *place;

   place = item ? elm_object_item_data_get(item) : NULL;

   return place ? place->path : NULL;
}

static char *
explore_place_text(void *data, Evas_Object *obj EINA_UNUSED, const char *part)
{
   Explore_Place *place;

   place = data;

   return !strcmp(part, "elm.text") ? elm_entry_utf8_to_markup(place->label) : NULL;
}

static Evas_Object *
explore_place_icon(void *data, Evas_Object *obj, const char *part)
{
   Explore_Place *place = data;
   Evas_Object *icon;
   int size;

   if (!place->icon || strcmp(part, "elm.swallow.icon")) return NULL;
   icon = explore_icon_add(place->window, obj, place->icon);
   if (!icon) return NULL;
   size = explore_list_icon_size(place->window, EXPLORE_LIST);
   evas_object_size_hint_min_set(icon, size, size);
   evas_object_size_hint_max_set(icon, size, size);
   return icon;
}

static void
explore_place_free(void *data, Evas_Object *obj EINA_UNUSED)
{
   Explore_Place *place;

   place = data;

   free(place->label);
   free(place->path);
   free(place);
}

static void
explore_place_open(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Place *place;

   place = data;

   explore_pane_go(place->window->active, place->path);
}

static Elm_Object_Item *
explore_place_add(Explore_Window *window, Elm_Genlist_Item_Class *style,
                  Elm_Object_Item *group, const char *label, const char *path,
                  const char *icon, Eina_Bool favorite)
{
   Explore_Place *place;
   Elm_Object_Item *item;

   place = calloc(1, sizeof(*place));

   if (!place) return NULL;
   place->window = window;
   place->label = strdup(label);
   place->path = path ? strdup(path) : NULL;
   place->icon = icon;
   place->favorite = favorite;
   if (!place->label || (path && !place->path))
     {
        explore_place_free(place, NULL);
        return NULL;
     }
   item = elm_genlist_item_append(window->places, style, place, group,
                                  path ? ELM_GENLIST_ITEM_NONE : ELM_GENLIST_ITEM_GROUP,
                                  path ? explore_place_open : NULL, place);
   if (!item)
     {
        explore_place_free(place, NULL);
        return NULL;
     }
   if (!path) elm_genlist_item_select_mode_set(item, ELM_OBJECT_SELECT_MODE_DISPLAY_ONLY);
   return item;
}

static Eina_List *
explore_favorite_find(Explore_Window *window, const char *path)
{
   Eina_List *node;
   const char *favorite;
   char *canonical, *resolved;
   Eina_Bool match;

   if (!path) return NULL;
   EINA_LIST_FOREACH((*explore_application_favorites(window)), node, favorite)
     if (!strcmp(favorite, path)) return node;
   canonical = realpath(path, NULL);
   if (!canonical) return NULL;
   EINA_LIST_FOREACH((*explore_application_favorites(window)), node, favorite)
     {
        if (!strcmp(favorite, canonical)) break;
        resolved = realpath(favorite, NULL);
        match = resolved && !strcmp(resolved, canonical);
        free(resolved);
        if (match) break;
     }
   free(canonical);
   return node;
}

Eina_Bool
explore_favorite_contains(Explore_Window *window, const char *path)
{
   return !!explore_favorite_find(window, path);
}

static void
explore_favorite_menu(void *data, Evas_Object *obj, void *event)
{
   Explore_Window *window;
   const Explore_Place *place;
   Evas_Object *menu;

   window = data;
   place = elm_object_item_data_get(event);

   if (!place || !place->favorite) return;
   menu = explore_context_at(window, obj, place->path);
   if (!menu) return;
   explore_context_item(window, menu, "unfavorite", _("Remove from Favorites"),
                        explore_favorite_remove, window, EINA_TRUE);
   evas_object_show(menu);
}

static void
explore_favorite_checked(void *owner, void *data)
{
   Explore_Window *window;
   Explore_File_Operation *op;

   window = owner;
   op = data;

   if (op->error || !S_ISDIR(op->info.st_mode))
     {
        explore_status_set(window, _("The folder is no longer available"));
        return;
     }
   if (explore_favorite_contains(window, op->destination))
     {
        explore_status_set(window, _("Folder is already in Favorites"));
        return;
     }
   (*explore_application_favorites(window)) = eina_list_append((*explore_application_favorites(window)), op->destination);
   if (eina_list_last_data_get((*explore_application_favorites(window))) != op->destination) return;
   op->destination = NULL;
   explore_windows_refresh_favorites(window);
   explore_preferences_changed(window);
}

void
explore_favorite_remove(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Eina_List *node;
   char *favorite;

   window = data;
   node = explore_favorite_find(window, window->context_path);
   if (!node) return;
   favorite = eina_list_data_get(node);
   (*explore_application_favorites(window)) = eina_list_remove_list((*explore_application_favorites(window)), node);
   explore_windows_refresh_favorites(window);
   free(favorite);
   explore_preferences_changed(window);
}

void
explore_favorite_select(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_File_Operation *op;

   window = data;
   if (explore_favorite_contains(window, window->context_path))
     {
        explore_status_set(window, _("Folder is already in Favorites"));
        return;
     }
   if (!window->context_directory) return;
   if (eina_list_count((*explore_application_favorites(window))) >= EXPLORE_FAVORITE_LIMIT)
     {
        explore_status_set(window, _("Favorites is full"));
        return;
     }

   if (window->favorite_job) return;
   op = explore_file_operation_new(window->context_path);

   if (!op) return;
   op->action = EXPLORE_FILE_INSPECT_TARGET;
   if (!explore_job_start(&window->favorite_job, explore_file_operation_run,
                          explore_favorite_checked, explore_file_operation_free, window, op))
     explore_status_set(window, _("Could not check folder"));
}

void
explore_places_theme(Explore_Window *window)
{
   unsigned int i;
   const char *home;

   home = eina_environment_home_get();
   const struct { const char *name, *path, *icon; } places[] = {
      { _("Home"), home ? home : "/", "home" },
      { _("Desktop"), efreet_desktop_dir_get(), "desktop" },
      { _("Documents"), efreet_documents_dir_get(), "documents" },
      { _("Downloads"), efreet_download_dir_get(), "downloads" },
      { _("Pictures"), efreet_pictures_dir_get(), "pictures" },
      { _("File System"), "/", "filesystem" },
   };
   Elm_Genlist_Item_Class *heading;
   Elm_Genlist_Item_Class *row;
   Elm_Object_Item *group;
   Eina_List *node;
   const char *favorite, *background;
   Evas_Object *edje;
   int r, g, b;
   Eina_Bool custom, separate_rows, themed_icons;

   heading = elm_genlist_item_class_new();
   row = elm_genlist_item_class_new();

   if (!heading || !row)
     {
        if (heading) elm_genlist_item_class_free(heading);
        if (row) elm_genlist_item_class_free(row);
        return;
     }
   custom = elm_layout_data_get(window->layout, "retro_artwork") != NULL;
   separate_rows = elm_layout_data_get(window->layout, "places_style") != NULL;

   themed_icons = custom || elm_layout_data_get(window->layout, "place_icons") != NULL;

   heading->item_style = custom || separate_rows ? "explore_place_heading" : "group_index";
   heading->func.text_get = explore_place_text;
   heading->func.del = explore_place_free;
   row->item_style = separate_rows ? "explore_place" : explore_list_item_style(window);
   row->func.text_get = explore_place_text;
   row->func.content_get = explore_place_icon;
   row->func.del = explore_place_free;
   elm_object_style_set(window->places, custom || separate_rows ? "explore/rails" : "default");
   background = elm_layout_data_get(window->layout, "places_body");
   edje = elm_layout_edje_get(window->places);
   if (background && sscanf(background, "%d %d %d", &r, &g, &b) == 3)
     edje_object_color_class_set(edje, "/bg/normal/scroller/base", r, g, b, 255,
                                 255, 255, 255, 255, 255, 255, 255, 255);
   else
     edje_object_color_class_del(edje, "/bg/normal/scroller/base");
   elm_genlist_clear(window->places);
   group = explore_place_add(window, heading, NULL, _("Places"), NULL, NULL, EINA_FALSE);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(places); i++)
     {
        if (!places[i].path || (i > 0 && i < EINA_C_ARRAY_LENGTH(places) - 1 &&
                               home && !strcmp(places[i].path, home))) continue;
        explore_place_add(window, row, group, places[i].name, places[i].path,
                          themed_icons || i == 0 ? places[i].icon : "folder", EINA_FALSE);
     }
   explore_place_add(window, row, group, _("Trash"), EXPLORE_TRASH_PATH, "trash", EINA_FALSE);
   if ((*explore_application_favorites(window)))
     {
        group = explore_place_add(window, heading, NULL, _("Favorites"), NULL, NULL, EINA_FALSE);
        EINA_LIST_FOREACH((*explore_application_favorites(window)), node, favorite)
          {
             const char *name;

             name = strrchr(favorite, '/');

             explore_place_add(window, row, group, name && name[1] ? name + 1 : favorite,
                               favorite, themed_icons ? "favorite" : "folder", EINA_TRUE);
          }
     }
   elm_genlist_item_class_free(row);
   elm_genlist_item_class_free(heading);
}

Evas_Object *
explore_places_add(Explore_Window *window, Evas_Object *parent)
{
   window->places = elm_genlist_add(parent);
   elm_genlist_mode_set(window->places, ELM_LIST_COMPRESS);
   elm_genlist_select_mode_set(window->places, ELM_OBJECT_SELECT_MODE_ALWAYS);
   evas_object_smart_callback_add(window->places, "clicked,right", explore_favorite_menu, window);
   explore_drop_target_bind(window, window->places);
   evas_object_show(window->places);
   return window->places;
}
