#define _POSIX_C_SOURCE 200809L
#include "explore_window.h"

#include <Ecore_File.h>
#include <Efreet.h>
#include <Efreet_Mime.h>
#include <stdlib.h>
#include <string.h>

#include "explore_i18n.h"
#include "explore_process.h"

typedef struct
{
   Explore_Window *window;
   Evas_Object *menu;
   Elm_Object_Item *parent;
   const char *mime;
   char **desktops;
   Eina_Hash *found, *removed;
   Eina_List *preferred, *alternatives;
} Explore_Open_With;

static const char *
explore_open_with_terminal(void)
{
   static const char *const terminals[] = {
      "xdg-terminal-exec", "terminology", "x-terminal-emulator", "xterm"
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(terminals); i++)
     if (ecore_file_app_installed(terminals[i])) return terminals[i];
   return NULL;
}

static Eina_List *
explore_open_with_commands(Efreet_Desktop *desktop, Eina_List *files)
{
   Efreet_Desktop entry = *desktop;
   Eina_List *commands;
   const char *field, *expanded;
   char *exec;

   for (field = strchr(entry.exec, '%'); field && field[1]; field = strchr(field + 2, '%'))
     if (strchr("fFuU", field[1])) return efreet_desktop_command_local_get(desktop, files);

   /* Some registered handlers accept a filename but omit the field code. */
   expanded = eina_slstr_printf("%s %%f", entry.exec);
   exec = expanded ? strdup(expanded) : NULL;
   if (!exec) return NULL;
   entry.exec = exec;
   commands = efreet_desktop_command_local_get(&entry, files);
   free(exec);
   return commands;
}

static void
explore_open_with_launch(void *data, Evas_Object *menu, void *event EINA_UNUSED)
{
   static const char script[] =
      "if [ -n \"$1\" ]; then cd -- \"$1\" || exit; fi; exec sh -c \"$2\"";
   Explore_Window *window = evas_object_data_get(menu, "explore.open_with.owner");
   Efreet_Desktop *desktop = data;
   const char *terminal = desktop->terminal ? explore_open_with_terminal() : NULL;
   const char *args[9];
   Eina_List *files, *commands;
   char *command;
   unsigned int start = 0;
   Eina_Bool launched = EINA_FALSE;

   if (!window || !window->context_path) return;
   if (desktop->terminal && !terminal) goto report;
   files = eina_list_append(NULL, window->context_path);
   if (!files) goto report;
   commands = explore_open_with_commands(desktop, files);
   eina_list_free(files);

   if (terminal)
     {
        args[start++] = terminal;
        if (strcmp(terminal, "xdg-terminal-exec")) args[start++] = "-e";
     }
   args[start++] = "sh";
   args[start++] = "-c";
   args[start++] = script;
   args[start++] = "explore-open-with";
   args[start++] = desktop->path ? desktop->path : "";

   EINA_LIST_FREE(commands, command)
     {
        args[start] = command;
        args[start + 1] = NULL;
        if (explore_process_run(args, 0)) launched = EINA_TRUE;
        free(command);
     }

report:
   if (!launched)
     explore_status_set(window, eina_slstr_printf(_("Could not open with %s: %s"),
                        desktop->name, _("Application launch failed")));
}

static void
explore_open_with_app_free(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   efreet_desktop_free(data);
}

static Evas_Object *
explore_open_with_icon(Explore_Open_With *apps, const char *name)
{
   Evas_Object *icon;

   if (!name || !name[0]) return explore_icon_add(apps->window, apps->menu, "open");
   icon = elm_icon_add(apps->menu);
   if (!icon) return NULL;
   if (name[0] == '/' ? elm_image_file_set(icon, name, NULL) : elm_icon_standard_set(icon, name))
     {
        evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(20), ELM_SCALE_SIZE(20));
        return icon;
     }

   evas_object_del(icon);
   return explore_icon_add(apps->window, apps->menu, "open");
}

static Eina_Bool
explore_open_with_environment_has(Explore_Open_With *apps, const Eina_List *environments)
{
   const Eina_List *node;
   const char *environment;
   char **name;

   EINA_LIST_FOREACH(environments, node, environment)
     for (name = apps->desktops; name && *name; name++)
       if (!strcmp(*name, environment)) return EINA_TRUE;
   return EINA_FALSE;
}

static void
explore_open_with_add(Explore_Open_With *apps, const char *id,
                      Efreet_Desktop *desktop, Eina_Bool preferred)
{
   Efreet_Desktop *existing;
   Eina_List **entries;

   if (!strcmp(id, "explore.desktop") || eina_hash_find(apps->removed, id)) return;
   existing = eina_hash_find(apps->found, id);
   if (existing)
     {
        if (preferred && eina_list_data_find(apps->alternatives, existing))
          {
             apps->preferred = eina_list_append(apps->preferred, existing);
             if (eina_list_last_data_get(apps->preferred) == existing)
               apps->alternatives = eina_list_remove(apps->alternatives, existing);
          }
        return;
     }
   if (desktop->type != EFREET_DESKTOP_TYPE_APPLICATION || desktop->hidden ||
       !desktop->name || !desktop->exec || !desktop->exec[0]) return;
   if (!preferred && (desktop->no_display ||
       (desktop->only_show_in && !explore_open_with_environment_has(apps, desktop->only_show_in)) ||
       explore_open_with_environment_has(apps, desktop->not_show_in))) return;
   if (desktop->try_exec && !ecore_file_app_installed(desktop->try_exec)) return;
   if (desktop->terminal && !explore_open_with_terminal()) return;

   entries = preferred ? &apps->preferred : &apps->alternatives;
   *entries = eina_list_append(*entries, desktop);
   if (eina_list_last_data_get(*entries) != desktop) return;
   if (!eina_hash_add(apps->found, id, desktop))
     {
        *entries = eina_list_remove_list(*entries, eina_list_last(*entries));
        return;
     }
   efreet_desktop_ref(desktop);
}

static void
explore_open_with_items(Explore_Open_With *apps, Eina_List *entries)
{
   Efreet_Desktop *desktop;

   EINA_LIST_FREE(entries, desktop)
     {
        Elm_Object_Item *item = elm_menu_item_add(apps->menu, apps->parent, NULL, desktop->name,
                                                  explore_open_with_launch, desktop);

        if (!item)
          {
             efreet_desktop_free(desktop);
             continue;
          }
        elm_object_item_del_cb_set(item, explore_open_with_app_free);
        elm_object_item_part_content_set(item, NULL, explore_open_with_icon(apps, desktop->icon));
     }
}

static Efreet_Desktop *
explore_open_with_find(const char *id)
{
   const Eina_List *node;
   const char *directory, *path;

   /* The direct paths also cover new applications before the Efreet cache updates. */
   path = eina_slstr_printf("%s/applications/%s", efreet_data_home_get(), id);
   if (ecore_file_exists(path)) return efreet_desktop_new(path);
   EINA_LIST_FOREACH(efreet_data_dirs_get(), node, directory)
     {
        path = eina_slstr_printf("%s/applications/%s", directory, id);
        if (ecore_file_exists(path)) return efreet_desktop_new(path);
     }
   return efreet_util_desktop_file_id_find(id);
}

static void
explore_open_with_entries(Explore_Open_With *apps, Efreet_Ini *ini, const char *section,
                          Eina_Bool remove, Eina_Bool preferred)
{
   const char *value;
   char *list, *id, *state;

   if (!efreet_ini_section_set(ini, section)) return;
   value = efreet_ini_string_get(ini, apps->mime);
   if (!value) return;
   list = strdup(value);
   if (!list) return;
   for (id = strtok_r(list, ";", &state); id; id = strtok_r(NULL, ";", &state))
     {
        Efreet_Desktop *desktop;
        size_t length = strlen(id);

        if (length <= 8 || strcmp(id + length - 8, ".desktop") || strchr(id, '/')) continue;
        if (eina_hash_find(apps->removed, id) ||
            (!preferred && eina_hash_find(apps->found, id))) continue;
        if (remove)
          eina_hash_add(apps->removed, id, apps);
        else if ((desktop = explore_open_with_find(id)))
          {
             explore_open_with_add(apps, id, desktop, preferred);
             efreet_desktop_free(desktop);
          }
     }
   free(list);
}

static void
explore_open_with_mimeapps(Explore_Open_With *apps, const char *path, Eina_Bool desktop_specific)
{
   Efreet_Ini *ini = efreet_ini_new(path);

   if (!ini) return;
   if (!desktop_specific)
     explore_open_with_entries(apps, ini, "Removed Associations", EINA_TRUE, EINA_FALSE);
   explore_open_with_entries(apps, ini, "Default Applications", EINA_FALSE, EINA_TRUE);
   if (!desktop_specific)
     explore_open_with_entries(apps, ini, "Added Associations", EINA_FALSE, EINA_FALSE);
   efreet_ini_free(ini);
}

static void
explore_open_with_location(Explore_Open_With *apps, const char *directory)
{
   char **name;

   for (name = apps->desktops; name && *name; name++)
     {
        char *lower = strdup(*name);

        if (!lower) continue;
        eina_str_tolower(&lower);
        if (!strchr(lower, '/'))
          explore_open_with_mimeapps(apps, eina_slstr_printf("%s/%s-mimeapps.list",
                                     directory, lower), EINA_TRUE);
        free(lower);
     }
   explore_open_with_mimeapps(apps, eina_slstr_printf("%s/mimeapps.list", directory), EINA_FALSE);
}

void
explore_open_with_menu_add(Explore_Window *window, Evas_Object *menu, const Explore_File *file)
{
   Explore_Open_With apps = {.window = window, .menu = menu};
   Elm_Object_Item *empty;
   Efreet_Desktop *desktop;
   Eina_List *registered;
   const Eina_List *node;
   const char *directory, *environment;

   apps.parent = elm_menu_item_add(menu, NULL, NULL, _("Open With"), NULL, NULL);
   if (!apps.parent) return;
   elm_object_item_part_content_set(apps.parent, NULL, explore_icon_add(window, menu, "open"));
   evas_object_data_set(menu, "explore.open_with.owner", window);

   apps.found = eina_hash_string_small_new(NULL);
   apps.removed = eina_hash_string_small_new(NULL);
   if (apps.found && apps.removed && elm_need_efreet() &&
       (apps.mime = efreet_mime_type_get(file->path)))
     {
        environment = getenv("XDG_CURRENT_DESKTOP");
        if (environment && environment[0]) apps.desktops = eina_str_split(environment, ":", 0);

        explore_open_with_location(&apps, efreet_config_home_get());
        EINA_LIST_FOREACH(efreet_config_dirs_get(), node, directory)
          explore_open_with_location(&apps, directory);
        explore_open_with_location(&apps, eina_slstr_printf("%s/applications", efreet_data_home_get()));
        EINA_LIST_FOREACH(efreet_data_dirs_get(), node, directory)
          explore_open_with_location(&apps, eina_slstr_printf("%s/applications", directory));

        explore_open_with_mimeapps(&apps, eina_slstr_printf("%s/applications/defaults.list",
                                    efreet_data_home_get()), EINA_TRUE);
        EINA_LIST_FOREACH(efreet_data_dirs_get(), node, directory)
          explore_open_with_mimeapps(&apps, eina_slstr_printf("%s/applications/defaults.list",
                                     directory), EINA_TRUE);

        registered = efreet_util_desktop_mime_list(apps.mime);
        EINA_LIST_FREE(registered, desktop)
          {
             const char *id = efreet_util_path_to_file_id(desktop->orig_path);

             explore_open_with_add(&apps, id ? id : desktop->orig_path, desktop, EINA_FALSE);
             efreet_desktop_free(desktop);
          }
     }

   explore_open_with_items(&apps, apps.preferred);
   explore_open_with_items(&apps, apps.alternatives);
   if (!elm_menu_item_subitems_get(apps.parent))
     {
        empty = elm_menu_item_add(menu, apps.parent, NULL, _("No associated applications"), NULL, NULL);
        if (empty) elm_object_item_disabled_set(empty, EINA_TRUE);
     }
   if (apps.desktops)
     {
        free(apps.desktops[0]);
        free(apps.desktops);
     }
   if (apps.found) eina_hash_free(apps.found);
   if (apps.removed) eina_hash_free(apps.removed);
}
