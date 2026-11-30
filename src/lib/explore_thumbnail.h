#ifndef EXPLORE_THUMBNAIL_H
#define EXPLORE_THUMBNAIL_H

#include <sys/stat.h>

char *explore_thumbnail_key(const char *directory, const char *source,
                            const struct stat *info);
int explore_thumbnail_supported(const char *path, const struct stat *info);

#endif
