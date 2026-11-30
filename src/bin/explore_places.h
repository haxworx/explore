#ifndef EXPLORE_PLACES_H
#define EXPLORE_PLACES_H

#include "explore_window.h"

Evas_Object *explore_places_add(Explore_Window *window, Evas_Object *parent);
const char *explore_place_directory_get(Elm_Object_Item *item);
void explore_places_theme(Explore_Window *window);
Eina_Bool explore_favorite_contains(Explore_Window *window, const char *path);
void explore_favorite_select(void *data, Evas_Object *obj, void *event);
void explore_favorite_remove(void *data, Evas_Object *obj, void *event);

#endif
