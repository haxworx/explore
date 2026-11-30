#define _GNU_SOURCE
#include "explore_delete.h"
#include "explore_clipboard.h"
#include "explore_transfers.h"
#include "explore_file_ops.h"
#include "explore_chrome.h"

#include <stdlib.h>
#include <string.h>
#include "explore_i18n.h"

typedef struct
{
   Explore_Window *window;
   Eina_List *operations;
   Explore_File_Operation *failed;
   unsigned int completed;
   Explore_File_Action action;
} Explore_Delete_Dialog;

static void
explore_delete_free(void *data)
{
   Explore_Delete_Dialog *dialog;
   Explore_File_Operation *op;

   dialog = data;
   EINA_LIST_FREE(dialog->operations, op) explore_file_operation_free(op);
   free(dialog);
}

static void
explore_delete_dialog_free(void *data, Evas *evas EINA_UNUSED,
                           Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;
   window->delete_dialog = NULL;
}

static void
explore_delete_run(void *data, Ecore_Thread *thread)
{
   Explore_Delete_Dialog *dialog;
   const Eina_List *node;
   Explore_File_Operation *op;

   dialog = data;
   EINA_LIST_FOREACH(dialog->operations, node, op)
     {
        if (ecore_thread_check(thread)) return;
        explore_file_operation_run(op, thread);
        if (op->error)
          {
             if (!dialog->failed) dialog->failed = op;
          }
        else dialog->completed++;
     }
}

static void explore_delete_report_error(Explore_Window *window, const char *message);

static void
explore_delete_done(void *owner, void *data)
{
   Explore_Window *window;
   Explore_Delete_Dialog *dialog;
   const Explore_File_Operation *op, *entry;
   const Eina_List *node;
   char *message;
   const char *verb;

   window = owner;
   dialog = data;
   op = dialog->failed;
   verb = dialog->action == EXPLORE_FILE_TRASH ? _("Moved to Trash") :
          dialog->action == EXPLORE_FILE_RESTORE ? _("Restored") : _("Deleted");
   explore_trash_refresh(window);
   EINA_LIST_FOREACH(dialog->operations, node, entry)
     {
        explore_windows_refresh_parent(window, entry->path);
        explore_windows_refresh_parent(window, entry->destination);
     }
   if (op)
     {
        if (asprintf(&message, _("%s %u of %u. %s: %s"),
                     verb, dialog->completed, eina_list_count(dialog->operations), strrchr(op->path, '/') + 1,
                     strerror(op->error)) < 0) return;
     }
   else
     {
        unsigned int count = dialog->completed;
        const char *format = dialog->action == EXPLORE_FILE_TRASH ?
                             P_("Moved %u item to Trash", "Moved %u items to Trash", count) :
                             dialog->action == EXPLORE_FILE_RESTORE ?
                             P_("Restored %u item", "Restored %u items", count) :
                             P_("Deleted %u item", "Deleted %u items", count);

        if (asprintf(&message, format, count) < 0) return;
     }
   explore_status_set(window, message);
   if (op) explore_delete_report_error(window, message);
   free(message);
}

static void
explore_delete_popup_free(void *data, Evas *evas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_delete_free(data);
}

static void
explore_delete_start(Explore_Delete_Dialog *dialog)
{
   Explore_Window *window;
   const char *message;

   window = dialog->window;
   message = dialog->action == EXPLORE_FILE_TRASH ? _("Moving to Trash…") :
             dialog->action == EXPLORE_FILE_RESTORE ? _("Restoring…") : _("Deleting…");
   if (explore_job_start(&window->delete_job, explore_delete_run, explore_delete_done,
                         explore_delete_free, window, dialog))
     explore_status_set(window, message);
   else
     explore_status_set(window, _("Could not start file operation"));
}

static void
explore_delete_accept(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Delete_Dialog *dialog;
   Explore_Window *window;

   dialog = data;
   window = dialog->window;
   if (explore_transfers_busy(window) || explore_file_mutations_busy(window))
     {
        elm_object_part_text_set(window->delete_dialog, "title,text", _("Wait for pending file operations"));
        return;
     }
   evas_object_event_callback_del_full(window->delete_dialog, EVAS_CALLBACK_DEL,
                                       explore_delete_popup_free, dialog);
   evas_object_del(window->delete_dialog);
   explore_delete_start(dialog);
}

static void
explore_delete_cancel(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static Evas_Object *
explore_delete_button(Evas_Object *popup, const char *part, const char *label,
                      Evas_Smart_Cb callback, void *data)
{
   Evas_Object *button;

   button = elm_button_add(popup);

   elm_object_text_set(button, label);
   evas_object_smart_callback_add(button, "clicked", callback, data);
   elm_object_part_content_set(popup, part, button);
   return button;
}

static void
explore_delete_report_error(Explore_Window *window, const char *message)
{
   Evas_Object *popup;
   char *markup;

   popup = explore_chrome_popup_add(window->win, window->layout);
   if (!popup) return;
   window->delete_dialog = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_delete_dialog_free, window);
   elm_object_part_text_set(popup, "title,text", _("File Operation"));
   markup = elm_entry_utf8_to_markup(message);
   elm_object_text_set(popup, markup);
   free(markup);
   elm_popup_content_text_wrap_type_set(popup, ELM_WRAP_MIXED);
   explore_delete_button(popup, "button1", "OK", explore_delete_cancel, popup);
   evas_object_show(popup);
}

static Eina_Bool
explore_delete_add(Explore_Delete_Dialog *dialog, const char *path, const struct stat *info)
{
   const char *name;
   Explore_File_Operation *op;

   name = strrchr(path, '/');
   if (!name || !name[1]) return EINA_FALSE;
   op = explore_file_operation_new(path);
   if (!op) return EINA_FALSE;
   op->action = dialog->action;
   op->info = *info;
   dialog->operations = eina_list_append(dialog->operations, op);
   if (eina_list_last_data_get(dialog->operations) == op) return EINA_TRUE;
   explore_file_operation_free(op);
   return EINA_FALSE;
}

void
explore_delete_confirm(Explore_Pane *pane, const char *path, const struct stat *info,
                       Explore_File_Action action)
{
   Explore_Window *window;
   const Eina_List *items, *node;
   Elm_Object_Item *item;
   Explore_Delete_Dialog *dialog;
   Evas_Object *popup, *cancel;
   char *message;
   unsigned int count;

   window = pane->window;
   if (explore_transfers_busy(window) || explore_file_mutations_busy(window))
     {
        explore_status_set(window, _("Wait for pending file operations."));
        return;
     }
   if (window->delete_dialog) return;
   items = explore_pane_selected_items(pane, path);
   if (!items && !path) return;
   dialog = calloc(1, sizeof(*dialog));
   if (!dialog) return;
   dialog->window = window;
   dialog->action = action;
   if (action == EXPLORE_FILE_DELETE && pane->path && !strcmp(pane->path, EXPLORE_TRASH_PATH))
     dialog->action = EXPLORE_FILE_TRASH_DELETE;
   EINA_LIST_FOREACH(items, node, item)
     {
        const Explore_File *file;

        file = elm_object_item_data_get(item);
        if (!explore_delete_add(dialog, file->path, &file->entry_info)) goto fail;
     }
   if (!items && !explore_delete_add(dialog, path, info)) goto fail;
   if (action == EXPLORE_FILE_TRASH || action == EXPLORE_FILE_RESTORE)
     {
        explore_delete_start(dialog);
        return;
     }
   count = eina_list_count(dialog->operations);
   if (count == 1)
     {
        const Explore_File_Operation *op;
        char *escaped;
        int result;

        op = eina_list_data_get(dialog->operations);
        escaped = elm_entry_utf8_to_markup(strrchr(op->path, '/') + 1);
        result = asprintf(&message, S_ISDIR(op->info.st_mode) ?
                          _("Delete <b>%s</b> and all its contents? This cannot be undone.") :
                          _("Delete <b>%s</b>? This cannot be undone."), escaped ? escaped : "");

        free(escaped);
        if (result < 0) goto fail;
     }
   else if (asprintf(&message, _("Delete <b>%u items</b> and any folder contents? This cannot be undone."), count) < 0) goto fail;

   popup = explore_chrome_popup_add(window->win, window->layout);
   if (!popup)
     {
        free(message);
        goto fail;
     }
   window->delete_dialog = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_delete_dialog_free, window);
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_delete_popup_free, dialog);
   elm_object_part_text_set(popup, "title,text", _("Delete Permanently?"));
   elm_object_text_set(popup, message);
   free(message);
   elm_popup_content_text_wrap_type_set(popup, ELM_WRAP_MIXED);
   cancel = explore_delete_button(popup, "button1", _("Cancel"), explore_delete_cancel, popup);
   explore_delete_button(popup, "button2", _("Delete"), explore_delete_accept, dialog);
   evas_object_show(popup);
   elm_object_focus_set(cancel, EINA_TRUE);
   return;

fail:
   explore_delete_free(dialog);
}
