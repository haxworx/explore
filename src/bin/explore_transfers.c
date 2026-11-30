#define _GNU_SOURCE
#include "explore_transfers.h"
#include "explore_clipboard.h"
#include "explore_chrome.h"
#include "explore_properties.h"

#include <errno.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static void explore_transfer_done(void *owner, void *data);

static void
explore_transfer_dialog_closed(void *data, Evas *canvas EINA_UNUSED,
                               Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;
   window->transfer_dialog = NULL;

}

static void
explore_transfer_message_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static void
explore_transfer_details_retheme(Explore_Window *window)
{
   const char *color;
   Evas_Object *background;
   int red, green, blue;

   if (!window->transfer_dialog) return;
   elm_object_theme_set(window->transfer_dialog, window->widget_theme);
   background = evas_object_data_get(window->transfer_dialog, "explore.background");
   if (!background) return;
   color = window->widget_theme ? elm_layout_data_get(window->layout, "body") : NULL;
   if (color && sscanf(color, "%d %d %d", &red, &green, &blue) == 3)
     elm_bg_color_set(background, red, green, blue);
   else
     elm_bg_color_set(background, -1, -1, -1);
}

static void
explore_transfer_show_report(Explore_Window *window, const Explore_Transfer *transfer,
                             const char *message)
{
   Evas_Object *popup, *background, *body, *button, *scroller, *entry;
   const Eina_List *node;
   const Explore_Transfer_Source *source;
   Eina_Strbuf *details;
   char *markup;

   if (window->transfer_dialog) evas_object_del(window->transfer_dialog);
   popup = elm_win_add(window->transfers_win ? window->transfers_win : window->win,
                       "explore-transfer-details", ELM_WIN_DIALOG_BASIC);
   if (!popup) return;
   window->transfer_dialog = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, explore_transfer_dialog_closed, window);
   elm_win_title_set(popup, transfer ? "File Transfer Details" : "Interrupted File Moves");
   elm_win_autodel_set(popup, EINA_TRUE);
   background = elm_bg_add(popup);
   evas_object_data_set(popup, "explore.background", background);
   evas_object_size_hint_weight_set(background, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(popup, background);
   evas_object_show(background);
   explore_transfer_details_retheme(window);
   body = elm_box_add(popup);
   elm_box_padding_set(body, ELM_SCALE_SIZE(10), ELM_SCALE_SIZE(10));
   evas_object_size_hint_weight_set(body, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(popup, body);
   evas_object_show(body);
   markup = elm_entry_utf8_to_markup(message);
   details = !transfer || transfer->total ? eina_strbuf_new() : NULL;
   if (details && markup)
     {
        eina_strbuf_append(details, markup);
        if (transfer && transfer->completed) eina_strbuf_append(details, "<br/><br/>Completed items");
        EINA_LIST_FOREACH(transfer ? transfer->sources : NULL, node, source)
          {
             char *path;

             if (!source->completed) continue;
             path = elm_entry_utf8_to_markup(source->path);
             if (!path) continue;
             eina_strbuf_append(details, "<br/>");
             eina_strbuf_append(details, path);
             free(path);
          }
        if (transfer && transfer->completed < transfer->total)
          {
             eina_strbuf_append(details, "<br/><br/>Unfinished items");
             EINA_LIST_FOREACH(transfer->sources, node, source)
               {
                  char *path;

                  if (source->completed) continue;
                  path = elm_entry_utf8_to_markup(source->path);
                  if (!path) continue;
                  eina_strbuf_append(details, "<br/>");
                  eina_strbuf_append(details, path);
                  free(path);
               }
          }
        scroller = elm_scroller_add(body);
        elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_AUTO);
        evas_object_size_hint_weight_set(scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
        evas_object_size_hint_align_set(scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);
        entry = elm_entry_add(scroller);
        elm_entry_editable_set(entry, EINA_FALSE);
        elm_entry_line_wrap_set(entry, ELM_WRAP_MIXED);
        evas_object_size_hint_weight_set(entry, EVAS_HINT_EXPAND, 0);
        evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, 0);
        elm_entry_entry_set(entry, eina_strbuf_string_get(details));
        elm_object_content_set(scroller, entry);
        elm_box_pack_end(body, scroller);
        evas_object_show(entry);
        evas_object_show(scroller);
     }
   else
     {
        entry = elm_label_add(body);
        elm_object_text_set(entry, markup);
        elm_label_line_wrap_set(entry, ELM_WRAP_MIXED);
        evas_object_size_hint_weight_set(entry, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
        evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, 0.5);
        elm_box_pack_end(body, entry);
        evas_object_show(entry);
     }
   if (details) eina_strbuf_free(details);
   free(markup);
   button = elm_button_add(body);
   elm_object_text_set(button, "Close");
   evas_object_smart_callback_add(button, "clicked", explore_transfer_message_close, popup);
   evas_object_size_hint_align_set(button, 1, 0.5);
   elm_box_pack_end(body, button);
   evas_object_show(button);
   evas_object_resize(popup, ELM_SCALE_SIZE(390), ELM_SCALE_SIZE(275));
   evas_object_show(popup);
   elm_win_activate(popup);
}

void
explore_transfers_show_recovery(Explore_Window *window)
{
   char *summary;

   summary = explore_transfer_recovery_summary();
   if (!summary) return;
   explore_transfer_show_report(window, NULL, summary);
   free(summary);
}

Eina_Bool
explore_transfers_busy(const Explore_Window *window)
{
   if (window->service) window = window->service;
   return window->transfer_active || window->transfer_queue || window->exit_after_transfers;
}

Eina_Bool
explore_file_mutations_busy(const Explore_Window *window)
{
   const Eina_List *node;
   const Explore_Window *browser;

   if (window->name_job || window->delete_job || window->property_mutations) return EINA_TRUE;
   EINA_LIST_FOREACH(explore_application_windows(window), node, browser)
     if (browser->name_job || browser->delete_job || browser->property_mutations) return EINA_TRUE;
   return EINA_FALSE;
}

static const char *
explore_transfer_verb(const Explore_Transfer *transfer)
{
   return transfer->move ? "Move" : "Copy";
}

static char *
explore_transfer_summary(const Explore_Transfer *transfer)
{
   const char *verb, *failed;
   char *message;
   int result;

   verb = transfer->move ? "Moved" : "Copied";
   failed = transfer->failed ? strrchr(transfer->failed, '/') : NULL;
   if (transfer->partial_destination)
     result = asprintf(&message, "%s %u of %u. A copy exists at %s. %s%s",
                       verb, transfer->completed, transfer->total, transfer->partial_destination,
                       transfer->recovery ? "Original data retained at " : "The source could not be removed: ",
                       transfer->recovery ? transfer->recovery : strerror(transfer->error));
   else if (transfer->recovery)
     result = asprintf(&message, "%s %u of %u. Original data retained at %s",
                       verb, transfer->completed, transfer->total, transfer->recovery);
   else if (transfer->stopped || transfer->error == ECANCELED)
     result = asprintf(&message, "Cancelled · %s %u of %u", verb, transfer->completed, transfer->total);
   else if (transfer->error)
     result = asprintf(&message, "%s %u of %u. %s: %s", verb, transfer->completed, transfer->total,
                       failed ? failed + 1 : "Transfer failed", strerror(transfer->error));
   else if (transfer->skipped)
     result = asprintf(&message, "%s %u of %u · %u skipped", verb, transfer->completed,
                       transfer->total, transfer->skipped);
   else
     result = asprintf(&message, "%s %u %s", verb, transfer->completed,
                       transfer->completed == 1 ? "item" : "items");
   return result < 0 ? NULL : message;
}

static void explore_transfer_kick(Explore_Window *window);
static void explore_transfers_render(Explore_Window *window);

static Eina_Bool
explore_transfer_source_affects(const char *source, const char *view)
{
   const char *slash;
   size_t parent_length, source_length;

   slash = strrchr(source, '/');
   if (!slash) return EINA_FALSE;
   parent_length = slash == source ? 1 : (size_t)(slash - source);
   if (strlen(view) == parent_length && !strncmp(source, view, parent_length)) return EINA_TRUE;
   source_length = strlen(source);
   return !strncmp(view, source, source_length) &&
          (!view[source_length] || view[source_length] == '/');
}

static void
explore_transfer_refresh_browser(Explore_Window *window, const Explore_Transfer *transfer,
                                 unsigned int progress, Eina_Bool partial_copy)
{
   Eina_Bool changed[EINA_C_ARRAY_LENGTH(window->panes)] = { EINA_FALSE };
   const Explore_Transfer_Source *source;
   const Eina_List *item;
   unsigned int index, i;
   const char *path;

   index = transfer->refreshed_items;
   item = transfer->refresh_next;
   for (; item && index < progress; index++, item = eina_list_next(item))
     {
        source = eina_list_data_get(item);
        if (!source->completed) continue;
        for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
          {
             path = window->panes[i].path;
             if (path && (!strcmp(path, transfer->directory) ||
                          (transfer->move && explore_transfer_source_affects(source->path, path))))
               changed[i] = EINA_TRUE;
          }
     }
   for (i = 0; i < EINA_C_ARRAY_LENGTH(window->panes); i++)
     {
        path = window->panes[i].path;
        if (changed[i] || (partial_copy && path && !strcmp(path, transfer->directory)))
          explore_pane_refresh(&window->panes[i]);
     }
}

static void
explore_transfer_refresh(Explore_Window *window, Explore_Transfer *transfer, Eina_Bool partial_copy)
{
   const Eina_List *node;
   Explore_Window *browser;
   unsigned int progress;

   if (!transfer || window->exit_after_transfers) return;
   /* The worker publishes this count after recording each committed or skipped item. */
   progress = atomic_load(&transfer->progress_items);
   if (progress == transfer->refreshed_items && !partial_copy) return;
   if (!window->windows) explore_transfer_refresh_browser(window, transfer, progress, partial_copy);
   EINA_LIST_FOREACH(window->windows, node, browser)
     explore_transfer_refresh_browser(browser, transfer, progress, partial_copy);
   while (transfer->refresh_next && transfer->refreshed_items < progress)
     {
        transfer->refresh_next = eina_list_next(transfer->refresh_next);
        transfer->refreshed_items++;
     }
}

static void
explore_transfer_finish(Explore_Window *window, Explore_Transfer *transfer)
{
   Explore_Transfer *old;
   char *message;

   window->transfer_active = NULL;
   window->transfer_pending = NULL;
   if (!window->exit_after_transfers) explore_clipboard_transfer_finished(window, transfer);
   message = explore_transfer_summary(transfer);
   if (message)
     {
        explore_status_set(window, message);
        free(message);
     }
   window->transfer_history = eina_list_prepend(window->transfer_history, transfer);
   if (eina_list_data_get(window->transfer_history) != transfer) explore_transfer_free(transfer);
   if (eina_list_count(window->transfer_history) > 20)
     {
        old = eina_list_last_data_get(window->transfer_history);
        window->transfer_history = eina_list_remove_list(window->transfer_history,
                                                          eina_list_last(window->transfer_history));
        explore_transfer_free(old);
     }
   explore_transfer_kick(window);
   explore_transfers_render(window);
}

static Eina_Bool
explore_transfer_run_active(Explore_Window *window)
{
   Explore_Transfer *transfer;

   transfer = window->transfer_active;
   transfer->references++;
   if (explore_job_start(&window->transfer_job, explore_transfer_run, explore_transfer_done,
                         explore_transfer_free, window, transfer)) return EINA_TRUE;
   transfer->error = EIO;
   return EINA_FALSE;
}

static void
explore_transfer_kick(Explore_Window *window)
{
   Explore_Transfer *transfer;

   if (window->transfer_active || explore_file_mutations_busy(window) || window->exit_after_transfers)
     return;
   while (window->transfer_queue)
     {
        transfer = eina_list_data_get(window->transfer_queue);
        if (transfer->prepare_job) break;
        window->transfer_queue = eina_list_remove_list(window->transfer_queue, window->transfer_queue);
        window->transfer_active = transfer;
        if (explore_transfer_run_active(window)) break;
        window->transfer_active = NULL;
        window->transfer_history = eina_list_prepend(window->transfer_history, transfer);
        if (eina_list_data_get(window->transfer_history) != transfer)
          explore_transfer_free(transfer);
     }
}

static void
explore_transfer_done(void *owner, void *data)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   Eina_Bool needs_recovery;

   window = owner;
   transfer = data;
   needs_recovery = window->exit_after_transfers && (transfer->recovery || transfer->partial_destination);
   if (needs_recovery) window->exit_after_transfers = EINA_FALSE;
   explore_transfer_refresh(window, transfer, !!transfer->partial_destination);
   if (!window->exit_after_transfers && !atomic_load(&transfer->cancel) &&
       !transfer->recovery && !transfer->partial_destination && transfer->error == EEXIST && transfer->failed)
     {
        window->transfer_pending = transfer;
        explore_status_set(window, "Transfer needs a decision");
        explore_transfers_show(window, NULL, NULL);
        return;
     }
   if (atomic_load(&transfer->cancel) && transfer->next && !transfer->recovery && !transfer->partial_destination)
     transfer->stopped = EINA_TRUE;
   explore_transfer_finish(window, transfer);
   if (needs_recovery) explore_transfers_show(window, NULL, NULL);
}

typedef enum
{
   EXPLORE_CONFLICT_STOP,
   EXPLORE_CONFLICT_SKIP,
   EXPLORE_CONFLICT_KEEP
} Explore_Conflict_Choice;

static void
explore_transfer_conflict_clicked(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   Explore_Conflict_Choice choice;

   window = data;
   transfer = window->transfer_pending;
   if (!transfer) return;
   choice = (intptr_t)evas_object_data_get(obj, "explore.conflict");
   window->transfer_pending = NULL;
   if (choice == EXPLORE_CONFLICT_STOP)
     {
        transfer->stopped = EINA_TRUE;
        explore_transfer_finish(window, transfer);
        return;
     }
   if (choice == EXPLORE_CONFLICT_SKIP)
     {
        transfer->skipped++;
        transfer->next = eina_list_next(transfer->next);
        atomic_store(&transfer->progress_items, transfer->completed + transfer->skipped);
     }
   else transfer->keep_both = EINA_TRUE;
   if (!explore_transfer_run_active(window)) explore_transfer_finish(window, transfer);
   else explore_transfers_render(window);
}

static void
explore_transfer_cancel_clicked(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   Eina_List *node;

   window = data;
   transfer = evas_object_data_get(obj, "explore.transfer");
   if (transfer == window->transfer_active && !window->transfer_pending)
     atomic_store(&transfer->cancel, true);
   else
     {
        node = eina_list_data_find_list(window->transfer_queue, transfer);
        if (node)
          {
             window->transfer_queue = eina_list_remove_list(window->transfer_queue, node);
             explore_job_cancel(&transfer->prepare_job);
             explore_transfer_free(transfer);
          }
     }
   explore_transfers_render(window);
}

static void
explore_transfer_history_clicked(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   char *message;

   window = data;
   transfer = evas_object_data_get(obj, "explore.transfer");
   message = explore_transfer_summary(transfer);
   if (message)
     {
        explore_transfer_show_report(window, transfer, message);
        free(message);
     }
}

static void
explore_transfers_text(Evas_Object *label, const char *text)
{
   char *markup;

   if (!label) return;
   markup = elm_entry_utf8_to_markup(text);
   elm_object_text_set(label, markup);
   free(markup);
}

static void
explore_transfers_pack(Evas_Object *box, Evas_Object *child)
{
   evas_object_size_hint_weight_set(child, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(child, EVAS_HINT_FILL, 0.5);
   elm_box_pack_end(box, child);
   evas_object_show(child);
}

static Evas_Object *
explore_transfers_label(Evas_Object *box, const char *text)
{
   Evas_Object *label;

   label = elm_label_add(box);
   elm_object_style_set(label, "default/left");
   elm_label_ellipsis_set(label, EINA_TRUE);
   explore_transfers_text(label, text);
   explore_transfers_pack(box, label);
   return label;
}

static Evas_Object *
explore_transfers_button(Evas_Object *box, const char *label, Evas_Smart_Cb callback,
                         Explore_Window *window, Explore_Transfer *transfer)
{
   Evas_Object *button;

   button = elm_button_add(box);
   elm_object_text_set(button, label);
   evas_object_data_set(button, "explore.transfer", transfer);
   evas_object_smart_callback_add(button, "clicked", callback, window);
   elm_box_pack_end(box, button);
   evas_object_show(button);
   return button;
}

static Evas_Object *
explore_transfers_group(Evas_Object *box, const char *title)
{
   Evas_Object *frame, *content;

   frame = elm_frame_add(box);
   elm_object_text_set(frame, title);
   content = elm_box_add(frame);
   elm_box_padding_set(content, ELM_SCALE_SIZE(8), ELM_SCALE_SIZE(6));
   elm_object_content_set(frame, content);
   evas_object_show(content);
   explore_transfers_pack(box, frame);
   return content;
}

static void
explore_transfers_progress_update(Explore_Window *window)
{
   Explore_Transfer *transfer;
   const char *current, *basename;
   uint64_t bytes, size, copied;
   unsigned int items;
   Eina_Bool pulsing;
   double value;
   char metrics[160], percentage[16];

   transfer = window->transfer_active;
   if (!transfer || !window->transfers_progress) return;
   current = atomic_load(&transfer->current);
   basename = current ? strrchr(current, '/') : NULL;
   bytes = atomic_load(&transfer->bytes);
   size = atomic_load(&transfer->file_size);
   copied = atomic_load(&transfer->file_bytes);
   items = atomic_load(&transfer->progress_items);
   value = items;
   if (size && current) value += copied < size ? (double)copied / size : 0.99;
   value /= transfer->total;
   pulsing = current && !transfer->byte_total && !size && !atomic_load(&transfer->cancel);
   if (elm_progressbar_pulse_get(window->transfers_progress) != pulsing)
     {
        if (!pulsing) elm_progressbar_pulse(window->transfers_progress, EINA_FALSE);
        elm_progressbar_pulse_set(window->transfers_progress, pulsing);
        if (pulsing) elm_progressbar_pulse(window->transfers_progress, EINA_TRUE);
     }
   if (!pulsing) elm_progressbar_value_set(window->transfers_progress, value);
   explore_transfers_text(window->transfers_filename, atomic_load(&transfer->cancel) ?
                          "Cancelling and cleaning up…" : basename ? basename + 1 : "Preparing files…");
   percentage[0] = '\0';
   if (!pulsing) snprintf(percentage, sizeof(percentage), "%.0f%% · ", value * 100);
   if (transfer->byte_total && bytes <= transfer->byte_total)
     snprintf(metrics, sizeof(metrics), "%s%u of %u items processed · %.1f / %.1f MiB copied",
              percentage, items, transfer->total, (double)bytes / (1024 * 1024),
              (double)transfer->byte_total / (1024 * 1024));
   else
     snprintf(metrics, sizeof(metrics), "%s%u of %u items processed · %.1f MiB copied",
              percentage, items, transfer->total, (double)bytes / (1024 * 1024));
   explore_transfers_text(window->transfers_metrics, metrics);
}

static void
explore_transfers_clear_history(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Transfer *transfer;

   window = data;
   if (window->transfer_dialog) evas_object_del(window->transfer_dialog);
   EINA_LIST_FREE(window->transfer_history, transfer) explore_transfer_free(transfer);
   explore_transfers_render(window);
}

static void
explore_transfers_render(Explore_Window *window)
{
   Explore_Transfer *transfer;
   Explore_Window *browser;
   const Eina_List *node;
   Evas_Object *group, *buttons, *button, *row, *labels, *separator;
   const char *failed;
   char title[100], *summary;
   unsigned int waiting;

   waiting = eina_list_count(window->transfer_queue);
   if (waiting || window->transfer_active)
     snprintf(title, sizeof(title), "Transfers (%u)", waiting + !!window->transfer_active);
   else snprintf(title, sizeof(title), "Transfers");
   if (window->transfers_button) elm_object_text_set(window->transfers_button, title);
   explore_properties_transfer_state(window);
   EINA_LIST_FOREACH(window->windows, node, browser)
     {
        if (browser->transfers_button) elm_object_text_set(browser->transfers_button, title);
        explore_properties_transfer_state(browser);
     }
   if (!window->transfers_rows) return;
   window->transfers_progress = NULL;
   window->transfers_filename = NULL;
   window->transfers_metrics = NULL;
   elm_box_clear(window->transfers_rows);
   transfer = window->transfer_active;
   if (transfer)
     {
        group = explore_transfers_group(window->transfers_rows,
                                       window->transfer_pending ? "Needs a decision" :
                                       atomic_load(&transfer->cancel) ? "Cancelling" : "In progress");
        snprintf(title, sizeof(title), "%s %u %s", explore_transfer_verb(transfer),
                 transfer->total, transfer->total == 1 ? "item" : "items");
        explore_transfers_label(group, title);
        explore_transfers_label(group, transfer->directory);
        buttons = elm_box_add(group);
        elm_box_horizontal_set(buttons, EINA_TRUE);
        elm_box_align_set(buttons, 1, 0.5);
        elm_box_padding_set(buttons, ELM_SCALE_SIZE(8), 0);
        if (window->transfer_pending)
          {
             failed = strrchr(transfer->failed, '/');
             summary = NULL;
             if (asprintf(&summary, "%u of %u finished. An item named %s already exists.",
                          transfer->completed, transfer->total, failed ? failed + 1 : transfer->failed) >= 0)
               {
                  button = explore_transfers_label(group, summary);
                  elm_label_ellipsis_set(button, EINA_FALSE);
                  elm_label_line_wrap_set(button, ELM_WRAP_MIXED);
                  free(summary);
               }
             button = explore_transfers_button(buttons, "Stop", explore_transfer_conflict_clicked, window, transfer);
             evas_object_data_set(button, "explore.conflict", (void *)(intptr_t)EXPLORE_CONFLICT_STOP);
             button = explore_transfers_button(buttons, "Skip", explore_transfer_conflict_clicked, window, transfer);
             evas_object_data_set(button, "explore.conflict", (void *)(intptr_t)EXPLORE_CONFLICT_SKIP);
             button = explore_transfers_button(buttons, "Keep Both", explore_transfer_conflict_clicked, window, transfer);
             evas_object_data_set(button, "explore.conflict", (void *)(intptr_t)EXPLORE_CONFLICT_KEEP);
          }
        else
          {
             window->transfers_filename = explore_transfers_label(group, "");
             window->transfers_progress = elm_progressbar_add(group);
             elm_progressbar_unit_format_set(window->transfers_progress, NULL);
             elm_progressbar_span_size_set(window->transfers_progress, 0);
             explore_transfers_pack(group, window->transfers_progress);
             window->transfers_metrics = explore_transfers_label(group, "");
             button = explore_transfers_button(buttons, "Cancel", explore_transfer_cancel_clicked, window, transfer);
             elm_object_disabled_set(button, atomic_load(&transfer->cancel));
             explore_transfers_progress_update(window);
          }
        explore_transfers_pack(group, buttons);
     }
   if (waiting)
     {
        snprintf(title, sizeof(title), "Waiting · %u", waiting);
        group = explore_transfers_group(window->transfers_rows, title);
        EINA_LIST_FOREACH(window->transfer_queue, node, transfer)
          {
             snprintf(title, sizeof(title), "%s %u %s", explore_transfer_verb(transfer),
                      transfer->total, transfer->total == 1 ? "item" : "items");
             if (eina_list_prev(node))
               {
                  separator = elm_separator_add(group);
                  elm_separator_horizontal_set(separator, EINA_TRUE);
                  explore_transfers_pack(group, separator);
               }
             row = elm_box_add(group);
             elm_box_horizontal_set(row, EINA_TRUE);
             elm_box_padding_set(row, ELM_SCALE_SIZE(10), 0);
             labels = elm_box_add(row);
             elm_box_padding_set(labels, 0, ELM_SCALE_SIZE(2));
             explore_transfers_label(labels, title);
             explore_transfers_label(labels, transfer->directory);
             explore_transfers_pack(row, labels);
             explore_transfers_button(row, "Remove from queue", explore_transfer_cancel_clicked, window, transfer);
             explore_transfers_pack(group, row);
          }
     }
   if (window->transfer_history)
     {
        group = explore_transfers_group(window->transfers_rows, "Recent");
        button = explore_transfers_button(group, "Clear History", explore_transfers_clear_history,
                                           window, NULL);
        evas_object_size_hint_align_set(button, 1, 0.5);
        EINA_LIST_FOREACH(window->transfer_history, node, transfer)
          {
             summary = explore_transfer_summary(transfer);
             if (!summary) continue;
             row = elm_box_add(group);
             elm_box_horizontal_set(row, EINA_TRUE);
             elm_box_padding_set(row, ELM_SCALE_SIZE(10), 0);
             explore_transfers_label(row, summary);
             explore_transfers_button(row, "Details", explore_transfer_history_clicked, window, transfer);
             explore_transfers_pack(group, row);
             free(summary);
          }
     }
   if (!waiting && !window->transfer_active && !window->transfer_history)
     explore_transfers_label(window->transfers_rows, "No transfers");
}

void
explore_transfers_sync(Explore_Window *window)
{
   explore_transfers_render(explore_service_window(window));
}

static void
explore_transfers_deleted(void *data, Evas *canvas EINA_UNUSED,
                          Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;

   window = data;
   window->transfers_win = NULL;
   window->transfers_layout = NULL;
   window->transfers_rows = NULL;
   window->transfers_progress = NULL;
   window->transfers_filename = NULL;
   window->transfers_metrics = NULL;
}

void
explore_transfers_retheme(Explore_Window *window)
{
   Evas_Object *scroller;

   window = explore_service_window(window);

   explore_transfer_details_retheme(window);
   if (!window->transfers_win) return;
   scroller = window->transfers_rows ?
     elm_layout_content_unset(window->transfers_layout, "explore.transfers") : NULL;
   elm_object_theme_set(window->transfers_win, window->widget_theme);
   elm_layout_file_set(window->transfers_layout, window->theme, "explore/transfers");
   explore_chrome_background_set(window->transfers_win, window->transfers_layout,
                                 !window->widget_theme);
   if (scroller) elm_layout_content_set(window->transfers_layout, "explore.transfers", scroller);
}

void
explore_transfers_show(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Evas_Object *scroller;

   window = data;
   if (window->service)
     {
        window->service->status_window = window;
        window = window->service;
     }
   window->transfer_show_at = 0;
   if (!window->transfers_win)
     {
        window->transfers_win = elm_win_add(window->win, "explore-transfers", ELM_WIN_BASIC);
        if (!window->transfers_win) return;
        elm_win_title_set(window->transfers_win, "Transfers");
        elm_win_autodel_set(window->transfers_win, EINA_TRUE);
        evas_object_event_callback_add(window->transfers_win, EVAS_CALLBACK_DEL,
                                       explore_transfers_deleted, window);
        window->transfers_layout = elm_layout_add(window->transfers_win);
        evas_object_size_hint_weight_set(window->transfers_layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
        elm_win_resize_object_add(window->transfers_win, window->transfers_layout);
        explore_transfers_retheme(window);
        scroller = elm_scroller_add(window->transfers_layout);
        elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_AUTO);
        window->transfers_rows = elm_box_add(scroller);
        elm_box_padding_set(window->transfers_rows, 0, ELM_SCALE_SIZE(10));
        evas_object_size_hint_weight_set(window->transfers_rows, EVAS_HINT_EXPAND, 0);
        evas_object_size_hint_align_set(window->transfers_rows, EVAS_HINT_FILL, 0);
        elm_object_content_set(scroller, window->transfers_rows);
        elm_layout_content_set(window->transfers_layout, "explore.transfers", scroller);
        evas_object_show(window->transfers_rows);
        evas_object_show(scroller);
        evas_object_show(window->transfers_layout);
        evas_object_resize(window->transfers_win, ELM_SCALE_SIZE(410), ELM_SCALE_SIZE(350));
     }
   explore_transfers_render(window);
   evas_object_show(window->transfers_win);
   elm_win_activate(window->transfers_win);
}

static Eina_Bool
explore_transfers_tick(void *data)
{
   Explore_Window *window;
   Explore_Transfer *previous;

   window = data;
   previous = window->transfer_active;
   explore_transfer_kick(window);
   if (previous != window->transfer_active) explore_transfers_render(window);
   else explore_transfers_progress_update(window);
   explore_transfer_refresh(window, window->transfer_active, EINA_FALSE);
   if (window->transfer_show_at && ecore_time_get() >= window->transfer_show_at &&
       !window->exit_after_transfers && (window->transfer_job || window->transfer_queue))
     explore_transfers_show(window, NULL, NULL);
   if (window->transfer_active || window->transfer_queue ||
       (window->exit_after_transfers && explore_file_mutations_busy(window))) return ECORE_CALLBACK_RENEW;

   window->transfer_timer = NULL;
   if (window->exit_after_transfers)
     evas_object_del(window->close_target ? window->close_target->win : window->win);
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
explore_transfer_move_contains(Eina_Hash *sources, const char *path)
{
   char *parent, *slash;
   Eina_Bool found;

   parent = strdup(path);
   if (!parent) return EINA_TRUE;
   for (;;)
     {
        found = !!eina_hash_find(sources, parent);
        if (found || !strcmp(parent, "/")) break;
        slash = strrchr(parent, '/');
        if (!slash) break;
        if (slash == parent) slash++;
        *slash = '\0';
     }
   free(parent);
   return found;
}

static Eina_Bool
explore_transfer_move_conflicts(const Explore_Transfer *move, const Explore_Transfer *other)
{
   Eina_Hash *sources;
   const Eina_List *node;
   const Explore_Transfer_Source *source;
   Eina_Bool conflict;

   if (!move->move) return EINA_FALSE;
   sources = eina_hash_string_superfast_new(NULL);
   if (!sources) return EINA_TRUE;
   EINA_LIST_FOREACH(move->sources, node, source)
     if (!eina_hash_find(sources, source->path) &&
         !eina_hash_direct_add(sources, source->path, source))
       {
          eina_hash_free(sources);
          return EINA_TRUE;
       }
   conflict = explore_transfer_move_contains(sources, other->directory);
   if (!conflict)
     EINA_LIST_FOREACH(other->sources, node, source)
       if ((conflict = explore_transfer_move_contains(sources, source->path))) break;
   eina_hash_free(sources);
   return conflict;
}

static Eina_Bool
explore_transfer_conflicting(const Explore_Transfer *first, const Explore_Transfer *second)
{
   return first && second &&
          (explore_transfer_move_conflicts(first, second) || explore_transfer_move_conflicts(second, first));
}

static Eina_Bool
explore_transfer_queue_conflicts(Explore_Window *window, const Explore_Transfer *transfer)
{
   const Eina_List *node;
   const Explore_Transfer *queued;

   if (explore_transfer_conflicting(window->transfer_active, transfer)) return EINA_TRUE;
   EINA_LIST_FOREACH(window->transfer_queue, node, queued)
     if (explore_transfer_conflicting(queued, transfer)) return EINA_TRUE;
   return EINA_FALSE;
}

static void
explore_transfer_prepared(void *owner, void *data)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   const Eina_List *node;
   const Explore_Transfer *earlier;

   window = owner;
   transfer = data;
   explore_transfer_apply_preparation(transfer);
   if (explore_transfer_conflicting(window->transfer_active, transfer))
     transfer->prepare_error = EBUSY;
   EINA_LIST_FOREACH(window->transfer_queue, node, earlier)
     {
        if (earlier == transfer) break;
        if (explore_transfer_conflicting(earlier, transfer))
          {
             transfer->prepare_error = EBUSY;
             break;
          }
     }
   explore_transfer_kick(window);
   explore_transfers_render(window);
}

Eina_Bool
explore_transfers_enqueue(Explore_Window *window, const char *uri, size_t length,
                          const char *directory, Eina_Bool move, Eina_Bool own)
{
   Explore_Transfer *transfer;

   if (window->service)
     {
        window->service->status_window = window;
        window = window->service;
     }
   if (window->exit_after_transfers) return EINA_FALSE;
   if (length > 1024 * 1024)
     {
        explore_status_set(window, "Too many file paths for one transfer");
        return EINA_FALSE;
     }
   transfer = explore_transfer_request(uri, length, directory, move);
   if (!transfer)
     {
        explore_status_set(window, "No local files or destination unavailable");
        return EINA_FALSE;
     }
   if (explore_transfer_queue_conflicts(window, transfer))
     {
        explore_transfer_free(transfer);
        explore_status_set(window, "A pending move uses one of these files or folders");
        return EINA_FALSE;
     }
   transfer->clipboard_generation = own ? window->clipboard_generation : 0;
   window->transfer_queue = eina_list_append(window->transfer_queue, transfer);
   if (eina_list_last_data_get(window->transfer_queue) != transfer)
     {
        explore_transfer_free(transfer);
        return EINA_FALSE;
     }
   if (!window->transfer_timer)
     window->transfer_timer = ecore_timer_add(0.15, explore_transfers_tick, window);
   if (!window->transfer_active && eina_list_count(window->transfer_queue) == 1)
     window->transfer_show_at = window->transfers_win ? 0 : ecore_time_get() + 1.0;
   if (!window->transfer_timer)
     {
        window->transfer_queue = eina_list_remove(window->transfer_queue, transfer);
        explore_transfer_free(transfer);
        explore_status_set(window, "Could not queue file transfer");
        return EINA_FALSE;
     }
   transfer->references++;
   if (!explore_job_start(&transfer->prepare_job, explore_transfer_prepare,
                          explore_transfer_prepared, explore_transfer_free, window, transfer))
     {
        window->transfer_queue = eina_list_remove(window->transfer_queue, transfer);
        explore_transfer_free(transfer);
        explore_status_set(window, "Could not prepare file transfer");
        return EINA_FALSE;
     }
   explore_transfers_render(window);
   return EINA_TRUE;
}

static void
explore_transfers_close_answer(void *data, Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Window *window;
   Explore_Transfer *transfer;
   Eina_Bool cancel;

   window = data;
   cancel = !!evas_object_data_get(obj, "explore.cancel");
   evas_object_del(window->transfer_close_dialog);
   window->transfer_close_dialog = NULL;
   if (!cancel) return;
   window->exit_after_transfers = EINA_TRUE;
   EINA_LIST_FREE(window->transfer_queue, transfer)
     {
        explore_job_cancel(&transfer->prepare_job);
        explore_transfer_free(transfer);
     }
   transfer = window->transfer_active;
   if (window->transfer_pending)
     {
        transfer->stopped = EINA_TRUE;
        explore_transfer_finish(window, transfer);
     }
   else if (transfer) atomic_store(&transfer->cancel, true);
   explore_transfers_render(window);
   if (!window->transfer_timer)
     window->transfer_timer = ecore_timer_add(0.15, explore_transfers_tick, window);
}

void
explore_transfers_request_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Window *window, *browser;
   Evas_Object *popup, *button;

   browser = data;
   window = explore_service_window(browser);
   if (window->exit_after_transfers || window->transfer_close_dialog) return;
   if (!explore_transfers_busy(window))
     {
        if (explore_file_mutations_busy(window))
          explore_status_set(window, "Wait for the current file operation to finish before closing.");
        else evas_object_del(browser->win);
        return;
     }

   popup = elm_popup_add(browser->win);
   if (!popup) return;
   window->transfer_close_dialog = popup;
   window->close_target = browser;
   elm_object_part_text_set(popup, "title,text", "Transfers Are Still Pending");
   elm_object_text_set(popup, "Keep Explore open, or cancel remaining transfers and close after cleanup.");
   elm_popup_content_text_wrap_type_set(popup, ELM_WRAP_MIXED);
   button = elm_button_add(popup);
   elm_object_text_set(button, "Keep Open");
   evas_object_smart_callback_add(button, "clicked", explore_transfers_close_answer, window);
   elm_object_part_content_set(popup, "button1", button);
   button = elm_button_add(popup);
   elm_object_text_set(button, "Cancel Transfers and Close");
   evas_object_data_set(button, "explore.cancel", window);
   evas_object_smart_callback_add(button, "clicked", explore_transfers_close_answer, window);
   elm_object_part_content_set(popup, "button2", button);
   evas_object_show(popup);
}

void
explore_transfers_close(Explore_Window *window)
{
   Explore_Transfer *transfer;

   explore_job_cancel(&window->transfer_job);
   if (window->transfer_timer) ecore_timer_del(window->transfer_timer);
   window->transfer_timer = NULL;
   if (window->transfer_close_dialog) evas_object_del(window->transfer_close_dialog);
   if (window->transfer_dialog) evas_object_del(window->transfer_dialog);
   if (window->transfers_win) evas_object_del(window->transfers_win);
   EINA_LIST_FREE(window->transfer_queue, transfer)
     {
        explore_job_cancel(&transfer->prepare_job);
        explore_transfer_free(transfer);
     }
   EINA_LIST_FREE(window->transfer_history, transfer) explore_transfer_free(transfer);
   if (window->transfer_active) explore_transfer_free(window->transfer_active);
   window->transfer_active = NULL;
   window->transfer_pending = NULL;
}
