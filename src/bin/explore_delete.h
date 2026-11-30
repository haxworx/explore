#ifndef EXPLORE_DELETE_H
#define EXPLORE_DELETE_H

#include "explore_window.h"
#include "explore_file_ops.h"

void explore_delete_confirm(Explore_Pane *pane, const char *path, const struct stat *info,
                            Explore_File_Action action);

#endif
