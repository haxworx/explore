#define _GNU_SOURCE
#include "explore_settings.h"

#include <Ecore_File.h>
#include <Efreet.h>
#include <Eet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Keep the IDs already stored in explore.eet when the picker changes order. */
static const int explore_theme_ids[EXPLORE_THEME_COUNT] = { 0, 1, 2, 7, 9, 10, 11, 14, 12, 15, 16, 17, 18, 19, 20 };

static int
explore_settings_theme_index(int id)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_theme_ids); i++)
     if (explore_theme_ids[i] == id) return i;
   return 0;
}

static const char *explore_size_keys[] = { "split_icons", "list_icons", "grid_icons" };

static int
explore_settings_read(Eet_File *file, const char *key, int fallback)
{
   int size, *value, result;

   value = eet_read(file, key, &size);
   result = value && size == sizeof(*value) ? *value : fallback;

   free(value);
   return result;
}

void
explore_settings_load(Explore_Settings *settings)
{
   const char *home;
   Eet_File *file;
   unsigned int i;
   int count, favorite_index;

   home = efreet_config_home_get();

   *settings = (Explore_Settings){ .view = EXPLORE_ICONS, .width = 1050, .height = 650,
                                  .icon_size = { 1, 1, 1 }, .places_percent = 23 };
   if (!home) return;
   file = eet_open(eina_slstr_printf("%s/explore/explore.eet", home), EET_FILE_MODE_READ);
   if (!file) return;
   settings->theme = explore_settings_theme_index(explore_settings_read(file, "theme", 0));
   settings->view = explore_settings_read(file, "view", EXPLORE_ICONS);
   settings->width = explore_settings_read(file, "width", 1050);
   settings->height = explore_settings_read(file, "height", 650);
   settings->hidden = !!explore_settings_read(file, "hidden", 0);
   if (settings->view < EXPLORE_SPLIT || settings->view > EXPLORE_ICONS)
     settings->view = EXPLORE_ICONS;
   if (settings->width < 640 || settings->width > 16384) settings->width = 1050;
   if (settings->height < 360 || settings->height > 16384) settings->height = 650;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_size_keys); i++)
     {
        int size;

        size = explore_settings_read(file, explore_size_keys[i], 1);

        if (size >= 0 && size < EXPLORE_ICON_SIZE_COUNT) settings->icon_size[i] = size;
     }
   settings->places_percent = explore_settings_read(file, "places_percent", 23);
   if (settings->places_percent <= 0 || settings->places_percent >= 100)
     settings->places_percent = 23;
   count = explore_settings_read(file, "favorite_count", 0);
   for (favorite_index = 0; favorite_index < MIN(count, EXPLORE_FAVORITE_LIMIT); favorite_index++)
     {
        char key[32];
        int size;
        char *path, *canonical;
        Eina_List *node;
        const char *existing;

        snprintf(key, sizeof(key), "favorite_%d", favorite_index);
        path = eet_read(file, key, &size);
        if (path && size > 1 && path[0] == '/' && memchr(path, '\0', size) == path + size - 1)
          {
             canonical = realpath(path, NULL);
             if (canonical)
               {
                  free(path);
                  path = canonical;
               }
             EINA_LIST_FOREACH(settings->favorites, node, existing)
               if (!strcmp(existing, path)) break;
             if (!node)
               {
                  settings->favorites = eina_list_append(settings->favorites, path);
                  if (eina_list_last_data_get(settings->favorites) == path) continue;
               }
          }
        free(path);
     }
   eet_close(file);
}

void
explore_settings_clear(Explore_Settings *settings)
{
   char *path;

   EINA_LIST_FREE(settings->favorites, path) free(path);
}

static Eina_Bool
explore_settings_save_at(const Explore_Settings *settings, const char *home)
{
   const char *dir, *path;
   char *temporary;
   Eet_File *file;
   int fd, hidden, count;
   Eina_Bool ok;

   hidden = settings->hidden;
   count = eina_list_count(settings->favorites);
   ok = EINA_FALSE;

   if (!home) return EINA_FALSE;
   dir = eina_slstr_printf("%s/explore", home);
   if (!ecore_file_is_dir(dir) && !ecore_file_mkpath(dir)) return EINA_FALSE;
   path = eina_slstr_printf("%s/explore.eet", dir);
   if (asprintf(&temporary, "%s/.explore-XXXXXX", dir) < 0) return EINA_FALSE;
   fd = mkstemp(temporary);
   if (fd >= 0)
     {
        close(fd);
        file = eet_open(temporary, EET_FILE_MODE_WRITE);
        if (file)
          {
             const Eina_List *node;
             const char *favorite;
             unsigned int i, index;

             ok = eet_write(file, "theme", &explore_theme_ids[settings->theme], sizeof(int), 0) &&
                  eet_write(file, "view", &settings->view, sizeof(int), 0) &&
                  eet_write(file, "width", &settings->width, sizeof(int), 0) &&
                  eet_write(file, "height", &settings->height, sizeof(int), 0) &&
                  eet_write(file, "hidden", &hidden, sizeof(int), 0) &&
                  eet_write(file, "places_percent", &settings->places_percent, sizeof(int), 0) &&
                  eet_write(file, "favorite_count", &count, sizeof(int), 0);
             for (i = 0; ok && i < EINA_C_ARRAY_LENGTH(explore_size_keys); i++)
               ok = eet_write(file, explore_size_keys[i], &settings->icon_size[i], sizeof(int), 0);

             index = 0;

             EINA_LIST_FOREACH(settings->favorites, node, favorite)
               {
                  char key[32];

                  if (!ok) break;
                  snprintf(key, sizeof(key), "favorite_%u", index++);
                  ok = eet_write(file, key, favorite, strlen(favorite) + 1, 0);
               }
             if (eet_close(file) != EET_ERROR_NONE) ok = EINA_FALSE;
             if (ok) ok = rename(temporary, path) == 0;
          }
        if (!ok) unlink(temporary);
     }
   free(temporary);
   return ok;
}

Eina_Bool
explore_settings_save(const Explore_Settings *settings)
{
   return explore_settings_save_at(settings, efreet_config_home_get());
}

void
explore_settings_write_free(void *data)
{
   Explore_Settings_Write *write;

   write = data;

   explore_settings_clear(&write->settings);
   free(write->home);
   free(write);
}

Explore_Settings_Write *
explore_settings_write_new(const Explore_Settings *settings)
{
   const char *home;
   Explore_Settings_Write *write;
   Eina_List *node;
   const char *favorite;

   home = efreet_config_home_get();
   if (!home) return NULL;
   write = calloc(1, sizeof(*write));
   if (!write) return NULL;
   write->settings = *settings;
   write->settings.favorites = NULL;
   write->home = strdup(home);
   if (write->home)
     {
        EINA_LIST_FOREACH(settings->favorites, node, favorite)
          {
             char *copy;

             copy = strdup(favorite);

             if (!copy) break;
             write->settings.favorites = eina_list_append(write->settings.favorites, copy);
             if (eina_list_last_data_get(write->settings.favorites) == copy) continue;
             free(copy);
             break;
          }
        if (!node) return write;
     }
   explore_settings_write_free(write);
   return NULL;
}

void
explore_settings_write_run(void *data, Ecore_Thread *thread)
{
   Explore_Settings_Write *write;

   write = data;

   if (!ecore_thread_check(thread))
     write->saved = explore_settings_save_at(&write->settings, write->home);
}
