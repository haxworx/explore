#define _GNU_SOURCE
#include "explore_places.h"
#include "explore_file_ops.h"
#include "explore_clipboard.h"

#include <Efreet.h>
#include <stdlib.h>
#include <string.h>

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
   const Explore_Place *place = item ? elm_object_item_data_get(item) : NULL;

   return place ? place->path : NULL;
}

static char *
explore_place_text(void *data, Evas_Object *obj EINA_UNUSED, const char *part)
{
   Explore_Place *place = data;

   return !strcmp(part, "elm.text") ? elm_entry_utf8_to_markup(place->label) : NULL;
}

static Evas_Object *
explore_place_icon(void *data, Evas_Object *obj, const char *part)
{
   Explore_Place *place = data;

   if (!place->icon || strcmp(part, "elm.swallow.icon")) return NULL;
   return explore_icon_add(place->window, obj, place->icon);
}

static void
explore_place_free(void *data, Evas_Object *obj EINA_UNUSED)
{
   Explore_Place *place = data;

   free(place->label);
   free(place->path);
   free(place);
}

static void
explore_place_open(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Place *place = data;

   explore_pane_go(place->window->active, place->path);
}

static Elm_Object_Item *
explore_place_add(Explore_Window *window, Elm_Genlist_Item_Class *style,
                  Elm_Object_Item *group, const char *label, const char *path,
                  const char *icon, Eina_Bool favorite)
{
   Explore_Place *place = calloc(1, sizeof(*place));
   Elm_Object_Item *item;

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
   if (path) elm_object_item_tooltip_text_set(item, path);
   else elm_genlist_item_select_mode_set(item, ELM_OBJECT_SELECT_MODE_DISPLAY_ONLY);
   return item;
}

static Eina_List *
explore_favorite_find(Explore_Window *window, const char *path)
{
   Eina_List *node;
   const char *favorite;

   EINA_LIST_FOREACH(window->settings.favorites, node, favorite)
     if (!strcmp(favorite, path)) return node;
   return NULL;
}

Eina_Bool
explore_favorite_contains(Explore_Window *window, const char *path)
{
   return !!explore_favorite_find(window, path);
}

static void
explore_favorite_menu(void *data, Evas_Object *obj, void *event)
{
   Explore_Window *window = data;
   const Explore_Place *place = elm_object_item_data_get(event);
   Evas_Object *menu;

   if (!place || !place->favorite) return;
   menu = explore_context_at(window, obj, place->path);
   if (!menu) return;
   elm_menu_item_add(menu, NULL, NULL, "Remove from Favorites", explore_favorite_select, window);
   evas_object_show(menu);
}

static void
explore_favorite_checked(void *owner, void *data)
{
   Explore_Window *window = owner;
   Explore_File_Operation *op = data;

   if (op->error || !S_ISDIR(op->info.st_mode))
     {
        explore_status_set(window, "The folder is no longer available");
        return;
     }
   if (explore_favorite_contains(window, op->path)) return;
   window->settings.favorites = eina_list_append(window->settings.favorites, op->path);
   if (eina_list_last_data_get(window->settings.favorites) != op->path) return;
   op->path = NULL;
   explore_places_theme(window);
   explore_preferences_changed(window);
}

void
explore_favorite_select(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window = data;
   Eina_List *node = explore_favorite_find(window, window->context_path);

   if (node)
     {
        char *favorite = eina_list_data_get(node);

        window->settings.favorites = eina_list_remove_list(window->settings.favorites, node);
        explore_places_theme(window);
        free(favorite);
        explore_preferences_changed(window);
        return;
     }
   if (!window->context_directory) return;
   if (eina_list_count(window->settings.favorites) >= EXPLORE_FAVORITE_LIMIT)
     {
        explore_status_set(window, "Favorites is full");
        return;
     }

   if (window->favorite_job) return;
   Explore_File_Operation *op = explore_file_operation_new(window->context_path);

   if (!op) return;
   op->action = EXPLORE_FILE_INSPECT_TARGET;
   if (!explore_job_start(&window->favorite_job, explore_file_operation_run,
                          explore_favorite_checked, explore_file_operation_free, window, op))
     explore_status_set(window, "Could not check folder");
}

void
explore_places_theme(Explore_Window *window)
{
   const char *home = eina_environment_home_get();
   const struct { const char *name, *path, *icon; } places[] = {
      { "Home", home ? home : "/", "home" },
      { "Desktop", efreet_desktop_dir_get(), "folder" },
      { "Documents", efreet_documents_dir_get(), "folder" },
      { "Downloads", efreet_download_dir_get(), "folder" },
      { "Pictures", efreet_pictures_dir_get(), "folder" },
      { "File System", "/", "folder" },
   };
   Elm_Genlist_Item_Class *heading = elm_genlist_item_class_new();
   Elm_Genlist_Item_Class *row = elm_genlist_item_class_new();
   Elm_Object_Item *group;
   Eina_List *node;
   const char *favorite;

   if (!heading || !row)
     {
        if (heading) elm_genlist_item_class_free(heading);
        if (row) elm_genlist_item_class_free(row);
        return;
     }
   heading->item_style = "group_index";
   heading->func.text_get = explore_place_text;
   heading->func.del = explore_place_free;
   row->item_style = "default";
   row->func.text_get = explore_place_text;
   row->func.content_get = explore_place_icon;
   row->func.del = explore_place_free;
   elm_genlist_clear(window->places);
   group = explore_place_add(window, heading, NULL, "Places", NULL, NULL, EINA_FALSE);
   for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(places); i++)
     {
        if (!places[i].path || (i > 0 && i < EINA_C_ARRAY_LENGTH(places) - 1 &&
                               home && !strcmp(places[i].path, home))) continue;
        explore_place_add(window, row, group, places[i].name, places[i].path, places[i].icon, EINA_FALSE);
     }
   if (window->settings.favorites)
     {
        group = explore_place_add(window, heading, NULL, "Favorites", NULL, NULL, EINA_FALSE);
        EINA_LIST_FOREACH(window->settings.favorites, node, favorite)
          {
             const char *name = strrchr(favorite, '/');

             explore_place_add(window, row, group, name && name[1] ? name + 1 : favorite,
                               favorite, "folder", EINA_TRUE);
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
