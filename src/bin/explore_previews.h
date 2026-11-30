#ifndef EXPLORE_PREVIEWS_H
#define EXPLORE_PREVIEWS_H

#include "explore_directory.h"

typedef struct Explore_Previews Explore_Previews;
typedef void (*Explore_Previews_Cb)(void *data);

Explore_Previews *explore_previews_new(const char *bin_dir, Explore_Previews_Cb changed, void *data);
const char *explore_previews_path(const Explore_Previews *previews);
const char *explore_previews_request(Explore_Previews *previews, const Explore_File *file);
void explore_previews_reset(Explore_Previews *previews);
void explore_previews_free(Explore_Previews *previews);

#endif
