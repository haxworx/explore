#ifndef EXPLORE_CHROME_H
#define EXPLORE_CHROME_H

#include <Elementary.h>

Evas_Object *explore_chrome_add(Evas_Object *window, Evas_Object *layout);
void explore_chrome_palette_set(Evas_Object *layout, Eina_Bool stock);
void explore_chrome_background_set(Evas_Object *window, Evas_Object *layout, Eina_Bool stock);
void explore_chrome_theme(Evas_Object *window, Evas_Object *layout,
                          Evas_Object *controls, const char *file);

void explore_chrome_dialog_theme(Evas_Object *window, Elm_Theme *theme, const char *file,
                                 const char *group, Evas_Object *content);
Evas_Object *explore_chrome_popup_add(Evas_Object *parent, Evas_Object *layout);
void explore_chrome_entry_style(Evas_Object *entry, Evas_Object *layout, Eina_Bool themed);

#endif
