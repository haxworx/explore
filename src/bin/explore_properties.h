#ifndef EXPLORE_PROPERTIES_H
#define EXPLORE_PROPERTIES_H

#include "explore_window.h"

void explore_properties_show(Explore_Window *window, const char *path);
void explore_properties_previews_update(Explore_Window *window);
void explore_properties_transfer_state(Explore_Window *window);
void explore_properties_theme_update(Explore_Window *window);

#endif
