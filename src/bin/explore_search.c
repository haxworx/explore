#define _GNU_SOURCE
#include "explore_window.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "explore_chrome.h"
#include "explore_i18n.h"

#define SEARCH_LIMIT 1000
#define SEARCH_BLOCK 32768

typedef struct
{
   char *root, *query;
   Eina_List *paths;
   unsigned int count;
   Eina_Bool contents, hidden, limited, incomplete;
} Search_Request;

typedef struct
{
   Explore_Window *window;
   Explore_Pane *pane;
   Evas_Object *dialog, *box, *entry, *name_mode, *contents_mode, *results, *status;
   Elm_Genlist_Item_Class *result_class;
   char *root;
   Explore_Job *job;
} Search_Dialog;

static void
search_request_free(void *data)
{
   Search_Request *request = data;
   char *path;

   EINA_LIST_FREE(request->paths, path) free(path);
   free(request->query);
   free(request->root);
   free(request);
}

static Eina_Bool
search_file_matches(const char *path, const char *query, size_t length,
                    char *buffer, Ecore_Thread *thread)
{
   struct stat info;
   int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
   size_t retained = 0;
   Eina_Bool match = EINA_FALSE;
   ssize_t count;

   if (fd < 0) return EINA_FALSE;
   if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode))
     while (!ecore_thread_check(thread) &&
            (count = read(fd, buffer + retained, SEARCH_BLOCK)) > 0)
       {
          size_t available = retained + count;

          if (memchr(buffer + retained, '\0', count)) break;
          if (memmem(buffer, available, query, length))
            {
               match = EINA_TRUE;
               break;
            }
          retained = available < length ? available : length - 1;
          memmove(buffer, buffer + available - retained, retained);
       }
   close(fd);
   return match;
}

static void
search_work(void *data, Ecore_Thread *thread)
{
   Search_Request *request = data;
   size_t length = strlen(request->query);
   char *buffer = request->contents ? malloc(SEARCH_BLOCK + length) : NULL;
   Eina_List *directories = NULL;
   char *directory = strdup(request->root);

   if (!directory || (request->contents && !buffer))
     {
        request->incomplete = EINA_TRUE;
        free(directory);
        free(buffer);
        return;
     }
   directories = eina_list_append(directories, directory);
   while (directories)
     {
        Eina_File_Direct_Info *info;
        Eina_Iterator *iterator;

        directory = eina_list_data_get(directories);
        directories = eina_list_remove_list(directories, directories);
        iterator = eina_file_stat_ls(directory);

        if (!iterator) request->incomplete = EINA_TRUE;
        else
          {
             EINA_ITERATOR_FOREACH(iterator, info)
               {
                  const char *name = info->path + info->name_start;
                  char *path;

                  if (ecore_thread_check(thread)) break;
                  if (!request->hidden && name[0] == '.') continue;
                  if (info->type == EINA_FILE_DIR)
                    {
                       path = strdup(info->path);
                       if (path) directories = eina_list_append(directories, path);
                       else request->incomplete = EINA_TRUE;
                       continue;
                    }
                  if (request->contents)
                    {
                       if (info->type != EINA_FILE_REG ||
                           !search_file_matches(info->path, request->query, length, buffer, thread))
                         continue;
                    }
                  else if ((info->type != EINA_FILE_REG && info->type != EINA_FILE_LNK) ||
                           !strcasestr(name, request->query)) continue;

                  if (request->count == SEARCH_LIMIT)
                    {
                       request->limited = EINA_TRUE;
                       break;
                    }
                  path = strdup(info->path);
                  if (path)
                    {
                       request->paths = eina_list_append(request->paths, path);
                       request->count++;
                    }
                  else request->incomplete = EINA_TRUE;
               }
             eina_iterator_free(iterator);
          }
        free(directory);
        if (request->limited || ecore_thread_check(thread)) break;
     }
   EINA_LIST_FREE(directories, directory) free(directory);
   free(buffer);
}

static char *
search_result_text(void *data, Evas_Object *obj, const char *part EINA_UNUSED)
{
   Search_Dialog *search = evas_object_data_get(obj, "search");
   const char *relative = (const char *)data + strlen(search->root);

   return strdup(*relative == '/' ? relative + 1 : relative);
}

static void
search_result_free(void *data, Evas_Object *obj EINA_UNUSED)
{
   free(data);
}

static void
search_result_open(void *data, Evas_Object *obj EINA_UNUSED, void *event)
{
   Search_Dialog *search = data;
   const char *path = elm_object_item_data_get(event);

   if (path) explore_open_path(search->pane, path, ecore_file_is_dir(path));
}

static void
search_done(void *owner, void *data)
{
   Search_Dialog *search = owner;
   Search_Request *request = data;
   const Eina_List *node;
   const char *path;
   char status[160];

   EINA_LIST_FOREACH(request->paths, node, path)
     {
        char *copy = strdup(path);

        if (copy && !elm_genlist_item_append(search->results, search->result_class, copy,
                                             NULL, ELM_GENLIST_ITEM_NONE, NULL, NULL))
          free(copy);
     }
   if (request->limited)
     snprintf(status, sizeof(status), _("Showing the first %u matching files"), request->count);
   else if (request->incomplete)
     snprintf(status, sizeof(status), _("Matching files: %u (some folders could not be searched)"), request->count);
   else
     snprintf(status, sizeof(status), _("Matching files: %u"), request->count);
   elm_object_text_set(search->status, status);
}

static void
search_start(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Search_Dialog *search = data;
   char *query = elm_entry_markup_to_utf8(elm_entry_entry_get(search->entry));
   Search_Request *request;

   explore_job_cancel(&search->job);
   elm_genlist_clear(search->results);
   if (!query || !*query)
     {
        free(query);
        elm_object_text_set(search->status, _("Enter a search term"));
        return;
     }
   request = calloc(1, sizeof(*request));
   if (request)
     {
        request->query = query;
        request->root = strdup(search->root);
        request->contents = elm_radio_value_get(search->name_mode) == 1;
        request->hidden = search->window->settings.hidden;
        if (!request->root) search_request_free(request);
        else if (explore_job_start(&search->job, search_work, search_done,
                                   search_request_free, search, request))
          {
             elm_object_text_set(search->status, _("Searching…"));
             return;
          }
     }
   else free(query);
   elm_object_text_set(search->status, _("Could not start search"));
}

static void
search_deleted(void *data, Evas *canvas EINA_UNUSED, Evas_Object *obj EINA_UNUSED,
               void *event EINA_UNUSED)
{
   Search_Dialog *search = data;

   search->window->find_window = NULL;
   explore_job_cancel(&search->job);
   if (search->result_class) elm_genlist_item_class_free(search->result_class);
   free(search->root);
   free(search);
}

static void
search_pack(Evas_Object *box, Evas_Object *child, Eina_Bool horizontal, Eina_Bool vertical)
{
   evas_object_size_hint_weight_set(child, horizontal ? EVAS_HINT_EXPAND : 0,
                                   vertical ? EVAS_HINT_EXPAND : 0);
   evas_object_size_hint_align_set(child, EVAS_HINT_FILL, vertical ? EVAS_HINT_FILL : 0.5);
   elm_box_pack_end(box, child);
   evas_object_show(child);
}

void
explore_find_retheme(Explore_Window *window)
{
   Search_Dialog *search;
   Elm_Genlist_Item_Class *result_class;
   Elm_Object_Item *item;
   const char *radio_style = window->widget_theme ? "explore/search" : "default";

   if (!window->find_window) return;
   search = evas_object_data_get(window->find_window, "search");
   explore_chrome_dialog_theme(search->dialog, window->widget_theme, window->theme,
                               "explore/details", search->box);
   explore_chrome_entry_style(search->entry, window->layout, !!window->widget_theme);
   elm_object_style_set(search->name_mode, radio_style);
   elm_object_style_set(search->contents_mode, radio_style);

   result_class = elm_genlist_item_class_new();
   if (!result_class) return;
   result_class->item_style = window->widget_theme ? "explore" : "default";
   result_class->func.text_get = search_result_text;
   result_class->func.del = search_result_free;
   for (item = elm_genlist_first_item_get(search->results); item; item = elm_genlist_item_next_get(item))
     elm_genlist_item_item_class_update(item, result_class);
   if (search->result_class) elm_genlist_item_class_free(search->result_class);
   search->result_class = result_class;
}

void
explore_find_show(Explore_Window *window, Eina_Bool contents)
{
   Search_Dialog *search;
   Evas_Object *box, *row, *button;
   const char *root = window->active->path;

   if (!root || root[0] != '/') return;
   if (window->find_window)
     {
        search = evas_object_data_get(window->find_window, "search");
        if (search->pane == window->active && !strcmp(search->root, root))
          {
             elm_radio_value_set(search->name_mode, contents);
             elm_win_activate(search->dialog);
             elm_object_focus_set(search->entry, EINA_TRUE);
             elm_entry_select_all(search->entry);
             return;
          }
        evas_object_del(window->find_window);
     }

   search = calloc(1, sizeof(*search));
   if (!search) return;
   search->root = strdup(root);
   search->window = window;
   search->pane = window->active;
   search->dialog = search->root ? elm_win_add(window->win, "explore-find", ELM_WIN_BASIC) : NULL;
   if (!search->dialog)
     {
        free(search->root);
        free(search);
        return;
     }
   window->find_window = search->dialog;
   evas_object_data_set(search->dialog, "search", search);
   evas_object_event_callback_add(search->dialog, EVAS_CALLBACK_DEL, search_deleted, search);
   elm_win_title_set(search->dialog, _("Find Files"));
   elm_win_autodel_set(search->dialog, EINA_TRUE);
   elm_win_focus_highlight_enabled_set(search->dialog, EINA_TRUE);

   search->box = box = elm_box_add(search->dialog);
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(8));
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(box, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(box);
   row = elm_box_add(box);
   elm_box_horizontal_set(row, EINA_TRUE);
   elm_box_padding_set(row, ELM_SCALE_SIZE(8), 0);
   search_pack(box, row, EINA_TRUE, EINA_FALSE);
   search->entry = elm_entry_add(row);
   elm_entry_single_line_set(search->entry, EINA_TRUE);
   elm_entry_scrollable_set(search->entry, EINA_TRUE);
   elm_object_part_text_set(search->entry, "guide", _("Search term"));
   evas_object_smart_callback_add(search->entry, "activated", search_start, search);
   search_pack(row, search->entry, EINA_TRUE, EINA_FALSE);

   search->name_mode = elm_radio_add(row);
   elm_radio_state_value_set(search->name_mode, 0);
   elm_object_text_set(search->name_mode, _("File Name"));
   search_pack(row, search->name_mode, EINA_FALSE, EINA_FALSE);
   search->contents_mode = elm_radio_add(row);
   elm_radio_state_value_set(search->contents_mode, 1);
   elm_radio_group_add(search->contents_mode, search->name_mode);
   elm_object_text_set(search->contents_mode, _("File Contents"));
   search_pack(row, search->contents_mode, EINA_FALSE, EINA_FALSE);
   elm_radio_value_set(search->name_mode, contents);

   button = elm_button_add(row);
   elm_object_text_set(button, _("Find"));
   evas_object_smart_callback_add(button, "clicked", search_start, search);
   search_pack(row, button, EINA_FALSE, EINA_FALSE);

   search->results = elm_genlist_add(box);
   elm_genlist_mode_set(search->results, ELM_LIST_COMPRESS);
   evas_object_data_set(search->results, "search", search);
   evas_object_smart_callback_add(search->results, "activated", search_result_open, search);
   search_pack(box, search->results, EINA_TRUE, EINA_TRUE);
   search->status = elm_label_add(box);
   search_pack(box, search->status, EINA_TRUE, EINA_FALSE);
   explore_find_retheme(window);
   if (!search->result_class)
     {
        evas_object_del(search->dialog);
        return;
     }
   evas_object_resize(search->dialog, ELM_SCALE_SIZE(680), ELM_SCALE_SIZE(420));
   evas_object_show(search->dialog);
   elm_object_focus_set(search->entry, EINA_TRUE);
}
