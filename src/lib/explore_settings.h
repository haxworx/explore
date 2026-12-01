#ifndef EXPLORE_SETTINGS_H
#define EXPLORE_SETTINGS_H

#include <Ecore.h>

#define EXPLORE_THEME_COUNT 12
#define EXPLORE_ICON_SIZE_COUNT 3
#define EXPLORE_FAVORITE_LIMIT 512

typedef enum
{
   EXPLORE_SPLIT,
   EXPLORE_LIST,
   EXPLORE_ICONS
} Explore_View;

typedef struct
{
   int theme, view, width, height;
   Eina_Bool hidden;
   int icon_size[3], places_percent;
   Eina_List *favorites;
} Explore_Settings;

typedef struct
{
   Explore_Settings settings;
   char *home;
   Eina_Bool saved;
} Explore_Settings_Write;

Explore_Settings_Write *explore_settings_write_new(const Explore_Settings *settings);
void explore_settings_write_run(void *data, Ecore_Thread *thread);
void explore_settings_write_free(void *data);

void explore_settings_load(Explore_Settings *settings);
void explore_settings_clear(Explore_Settings *settings);
Eina_Bool explore_settings_save(const Explore_Settings *settings);

#endif
