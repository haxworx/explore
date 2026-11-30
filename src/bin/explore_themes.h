#ifndef EXPLORE_THEMES_H
#define EXPLORE_THEMES_H

#include "explore_window.h"

typedef struct
{
   const char *name, *label;
} Explore_Theme;

extern const Explore_Theme explore_themes[EXPLORE_THEME_COUNT];

char *explore_theme_path(const Explore_Window *window, const char *name);
void explore_theme_request(Explore_Window *window, const char *name);
void explore_theme_chooser_retheme(Explore_Window *owner);
void explore_theme_chooser_open(void *data, Evas_Object *obj, void *event);

#endif
