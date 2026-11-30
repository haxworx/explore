#ifndef EXPLORE_PROCESS_H
#define EXPLORE_PROCESS_H

#include <Ecore.h>

Ecore_Exe *explore_process_run(const char *const *arguments, Ecore_Exe_Flags flags);

#endif
