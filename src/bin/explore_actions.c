#define _GNU_SOURCE
#include "explore_window.h"
#include "explore_file_ops.h"
#include "explore_transfers.h"
#include "explore_chrome.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "explore_i18n.h"

typedef struct
{
   Explore_Window *window;
   Evas_Object *entry;
   Explore_File_Operation *operation;
   char *directory;
} Explore_Name_Dialog;

static void
explore_name_closed(void *data, Evas *evas EINA_UNUSED, Evas_Object *obj EINA_UNUSED,
                    void *event EINA_UNUSED)
{
   Explore_Name_Dialog *dialog;

   dialog = data;
   dialog->window->name_dialog = NULL;
   if (dialog->operation) explore_file_operation_free(dialog->operation);
   free(dialog->directory);
   free(dialog);
}

static void
explore_name_done(void *owner, void *data)
{
   Explore_Window *window;
   Explore_File_Operation *operation;
   char *message;

   window = owner;
   operation = data;
   if (!operation->error)
     {
        explore_windows_refresh_parent(window, operation->path);
        explore_status_set(window, operation->action == EXPLORE_FILE_RENAME ? _("Renamed") : _("Folder created"));
     }
   else if (asprintf(&message, "%s: %s",
                     operation->action == EXPLORE_FILE_RENAME ? _("Could not rename") : _("Could not create folder"),
                     strerror(operation->error)) >= 0)
     {
        explore_status_set(window, message);
        free(message);
     }
}

static void
explore_name_accept(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Name_Dialog *dialog;
   Explore_Window *window;
   Explore_File_Operation *operation;
   char *name, *path;

   dialog = data;
   window = dialog->window;
   if (explore_transfers_busy(window) || explore_file_mutations_busy(window))
     {
        elm_object_part_text_set(window->name_dialog, "title,text", _("Wait for pending file operations"));
        return;
     }
   name = elm_entry_markup_to_utf8(elm_entry_entry_get(dialog->entry));
   if (!name || !*name || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, ".."))
     {
        elm_object_part_text_set(window->name_dialog, "title,text", _("Enter a valid name"));
        free(name);
        return;
     }
   operation = dialog->operation;
   if (operation)
     {
        operation->name = name;
        dialog->operation = NULL;
     }
   else
     {
        operation = NULL;
        if (asprintf(&path, "%s/%s", dialog->directory, name) >= 0)
          {
             operation = explore_file_operation_new(path);
             free(path);
          }
        free(name);
        if (!operation) return;
        operation->action = EXPLORE_FILE_MKDIR;
     }
   evas_object_del(window->name_dialog);
   if (!explore_job_start(&window->name_job, explore_file_operation_run, explore_name_done,
                          explore_file_operation_free, window, operation))
     explore_status_set(window, _("Could not start file operation"));
}

static void
explore_name_cancel(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

void
explore_pane_name_dialog(Explore_Pane *pane, const char *path, const struct stat *info)
{
   Explore_Window *window;
   Explore_Name_Dialog *dialog;
   Evas_Object *popup, *cancel, *accept;
   char *markup;

   window = pane->window;
   if (explore_transfers_busy(window) || explore_file_mutations_busy(window))
     {
        explore_status_set(window, _("Wait for pending file operations."));
        return;
     }
   if (!pane->path || !strcmp(pane->path, EXPLORE_TRASH_PATH) ||
       window->name_dialog || window->name_job) return;
   dialog = calloc(1, sizeof(*dialog));
   if (!dialog) return;
   dialog->window = window;
   if (path)
     {
        dialog->operation = explore_file_operation_new(path);
        if (!dialog->operation) goto fail;
        dialog->operation->action = EXPLORE_FILE_RENAME;
        dialog->operation->info = *info;
     }
   else
     {
        dialog->directory = strdup(pane->path);
        if (!dialog->directory) goto fail;
     }
   popup = explore_chrome_popup_add(window->win, window->layout);
   if (!popup) goto fail;
   window->name_dialog = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_name_closed, dialog);
   elm_object_part_text_set(popup, "title,text", path ? _("Rename") : _("New Folder"));
   dialog->entry = elm_entry_add(popup);
   elm_entry_single_line_set(dialog->entry, EINA_TRUE);
   explore_chrome_entry_style(dialog->entry, window->layout, !!window->widget_theme);
   elm_entry_scrollable_set(dialog->entry, EINA_TRUE);
   evas_object_size_hint_min_set(dialog->entry, ELM_SCALE_SIZE(260), 0);
   markup = elm_entry_utf8_to_markup(path ? strrchr(path, '/') + 1 : "");
   elm_entry_entry_set(dialog->entry, markup);
   free(markup);
   elm_object_content_set(popup, dialog->entry);
   evas_object_show(dialog->entry);
   evas_object_smart_callback_add(dialog->entry, "activated", explore_name_accept, dialog);
   cancel = elm_button_add(popup);
   elm_object_text_set(cancel, _("Cancel"));
   evas_object_smart_callback_add(cancel, "clicked", explore_name_cancel, popup);
   elm_object_part_content_set(popup, "button1", cancel);
   accept = elm_button_add(popup);
   elm_object_text_set(accept, path ? _("Rename") : _("Create"));
   evas_object_smart_callback_add(accept, "clicked", explore_name_accept, dialog);
   elm_object_part_content_set(popup, "button2", accept);
   evas_object_show(popup);
   elm_object_focus_set(dialog->entry, EINA_TRUE);
   elm_entry_select_all(dialog->entry);
   return;

fail:
   if (dialog->operation) explore_file_operation_free(dialog->operation);
   free(dialog->directory);
   free(dialog);
}
