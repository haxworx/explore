#define _GNU_SOURCE
#include "explore_delete.h"
#include "explore_file_ops.h"

#include <stdlib.h>
#include <string.h>

typedef struct
{
   Explore_Window *window;
   Explore_File_Operation *operation;
} Explore_Delete_Dialog;

static void
explore_delete_dialog_free(void *data, Evas *evas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Delete_Dialog *dialog = data;

   dialog->window->delete_dialog = NULL;
   if (dialog->operation) explore_file_operation_free(dialog->operation);
   free(dialog);
}

static void
explore_delete_done(void *owner, void *data)
{
   Explore_Window *window = owner;
   const Explore_File_Operation *op = data;
   const char *name = strrchr(op->path, '/') + 1;
   char *message;

   if (op->error)
     {
        if (asprintf(&message, "Could not finish deleting %s: %s", name,
                     strerror(op->error)) < 0) return;
     }
   else if (asprintf(&message, "Deleted %s", name) < 0) return;
   explore_status_set(window, message);
   free(message);
}

static void
explore_delete_accept(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Delete_Dialog *dialog = data;
   Explore_Window *window = dialog->window;
   Explore_File_Operation *op = dialog->operation;

   dialog->operation = NULL;
   evas_object_del(window->delete_dialog);
   if (explore_job_start(&window->delete_job, explore_file_operation_run, explore_delete_done,
                         explore_file_operation_free, window, op))
     explore_status_set(window, "Deleting…");
   else
     explore_status_set(window, "Could not start deletion");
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
   Evas_Object *button = elm_button_add(popup);

   elm_object_text_set(button, label);
   evas_object_smart_callback_add(button, "clicked", callback, data);
   elm_object_part_content_set(popup, part, button);
   return button;
}

void
explore_delete_confirm(Explore_Window *window, const char *path, const struct stat *info)
{
   const char *name = path ? strrchr(path, '/') : NULL;
   Explore_File_Operation *op;
   Explore_Delete_Dialog *dialog;
   Evas_Object *popup, *cancel;
   char *escaped, *message;

   if (!name || !name[1] || window->delete_dialog || window->delete_job) return;
   op = explore_file_operation_new(path);
   if (!op) return;
   dialog = calloc(1, sizeof(*dialog));
   if (!dialog)
     {
        explore_file_operation_free(op);
        return;
     }
   popup = elm_popup_add(window->win);
   if (!popup)
     {
        explore_file_operation_free(op);
        free(dialog);
        return;
     }
   op->action = EXPLORE_FILE_DELETE;
   op->info = *info;
   dialog->window = window;
   dialog->operation = op;
   window->delete_dialog = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_delete_dialog_free, dialog);
   elm_object_part_text_set(popup, "title,text", "Delete Permanently?");
   escaped = elm_entry_utf8_to_markup(name + 1);
   if (asprintf(&message, S_ISDIR(info->st_mode) ?
                "Delete <b>%s</b> and all its contents? This cannot be undone." :
                "Delete <b>%s</b>? This cannot be undone.", escaped ? escaped : "") >= 0)
     {
        elm_object_text_set(popup, message);
        free(message);
     }
   free(escaped);
   elm_popup_content_text_wrap_type_set(popup, ELM_WRAP_MIXED);
   cancel = explore_delete_button(popup, "button1", "Cancel", explore_delete_cancel, popup);
   explore_delete_button(popup, "button2", "Delete", explore_delete_accept, dialog);
   evas_object_show(popup);
   elm_object_focus_set(cancel, EINA_TRUE);
}
