#ifndef EXPLORE_WATCH_H
#define EXPLORE_WATCH_H

#include <Ecore.h>
#include <Eio.h>

typedef struct Explore_Watch Explore_Watch;
typedef void (*Explore_Watch_Cb)(void *data);

Explore_Watch *explore_watch_add(const char *path, Explore_Watch_Cb changed,
                                 void *data);
Eina_Bool explore_watch_active(const Explore_Watch *watch);
void explore_watch_free(Explore_Watch *watch);

#endif
