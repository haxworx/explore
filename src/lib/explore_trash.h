#ifndef EXPLORE_TRASH_H
#define EXPLORE_TRASH_H

#include <Eina.h>

#define EXPLORE_TRASH_PATH "trash:///"

Eina_List *explore_trash_roots(void);
char *explore_trash_original_path(const char *root, const char *entry);
int explore_trash_put(const char *path);
int explore_trash_restore(const char *path);
int explore_trash_restore_to_origin(const char *path, char **restored_path);
int explore_trash_remove(const char *path);

#endif
