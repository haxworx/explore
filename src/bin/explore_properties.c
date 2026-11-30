#define _GNU_SOURCE
#include "explore_properties.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "explore_file_ops.h"
#include "explore_chrome.h"
#include "explore_job.h"
#include "explore_transfers.h"

typedef struct
{
   Explore_Window *owner;
   Evas_Object *window, *layout, *controls, *body, *preview;
   Evas_Object *name, *name_caption, *summary, *status, *rename, *permissions;
   Evas_Object *scroller, *fields, *permissions_frame, *role[3];
   Evas_Object *permission[9];
   char *path, *thumbnail;
   Eina_Bool thumbnail_ready;
   struct stat info;
   Explore_Job *job;
} Explore_Properties;

static void
explore_properties_text(Evas_Object *label, const char *text)
{
   char *markup;

   markup = elm_entry_utf8_to_markup(text);

   elm_object_text_set(label, markup);
   free(markup);
}

static void
explore_properties_status_set(Explore_Properties *props, const char *text)
{
   if (!*text)
     {
        if (evas_object_visible_get(props->status))
          {
             elm_box_unpack(props->fields, props->status);
             evas_object_hide(props->status);
          }
        return;
     }

   explore_properties_text(props->status, text);
   if (!evas_object_visible_get(props->status))
     {
        elm_box_pack_end(props->fields, props->status);
        evas_object_show(props->status);
     }
}

static void
explore_properties_deleted(void *data, Evas *evas EINA_UNUSED,
                           Evas_Object *obj, void *event EINA_UNUSED)
{
   Explore_Properties *props;

   props = data;

   props->owner->details = eina_list_remove(props->owner->details, obj);
   explore_job_cancel(&props->job);
   free(props->path);
   free(props->thumbnail);
   free(props);
}

static void
explore_properties_close(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Explore_Properties *props;

   props = data;

   evas_object_del(props->window);
}

static Evas_Object *
explore_properties_field(Explore_Properties *props, Evas_Object *box, const char *label)
{
   Evas_Object *caption;
   Evas_Object *entry;

   caption = elm_label_add(box);
   props->name_caption = caption;
   entry = elm_entry_add(box);

   elm_object_text_set(caption, label);
   evas_object_size_hint_align_set(caption, 0, 0.5);
   elm_box_pack_end(box, caption);
   evas_object_show(caption);
   elm_entry_single_line_set(entry, EINA_TRUE);
   elm_entry_scrollable_set(entry, EINA_TRUE);
   evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, 0.5);
   elm_box_pack_end(box, entry);
   evas_object_show(entry);
   return entry;
}

static const mode_t explore_permission_bits[] = {
   S_IRUSR, S_IWUSR, S_IXUSR, S_IRGRP, S_IWGRP, S_IXGRP, S_IROTH, S_IWOTH, S_IXOTH
};

static void
explore_properties_permissions_table(Explore_Properties *props, Evas_Object *box)
{
   unsigned int row;
   static const char *roles[] = { "Owner", "Group", "Others" };
   static const char *rights[] = { "Read", "Write", "Execute" };
   Evas_Object *frame;
   Evas_Object *table;

   frame = elm_frame_add(box);
   props->permissions_frame = frame;
   table = elm_table_add(frame);

   elm_object_text_set(frame, "Permissions");
   elm_table_padding_set(table, 12, 4);
   for (row = 0; row < EINA_C_ARRAY_LENGTH(roles); row++)
     {
        unsigned int col;
        Evas_Object *label;

        label = elm_label_add(table);
        props->role[row] = label;

        elm_object_text_set(label, roles[row]);
        evas_object_size_hint_align_set(label, 0.0, 0.5);
        elm_table_pack(table, label, 0, row, 1, 1);
        evas_object_show(label);
        for (col = 0; col < EINA_C_ARRAY_LENGTH(rights); col++)
          {
             unsigned int index;
             Evas_Object *check;

             index = row * EINA_C_ARRAY_LENGTH(rights) + col;

             check = elm_check_add(table);

             props->permission[index] = check;
             elm_object_text_set(check, rights[col]);
             elm_object_disabled_set(check, EINA_TRUE);
             elm_table_pack(table, check, col + 1, row, 1, 1);
             evas_object_show(check);
          }
     }
   elm_object_content_set(frame, table);
   evas_object_show(table);
   evas_object_size_hint_align_set(frame, EVAS_HINT_FILL, 0.5);
   elm_box_pack_end(box, frame);
   evas_object_show(frame);
}

static void
explore_properties_preview(Explore_Properties *props)
{
   Explore_File file;
   const char *thumbnail;
   const char *group;

   file = (Explore_File){ .path = props->path, .thumbnail = props->thumbnail,
                         .thumbnail_ready = props->thumbnail_ready };

   thumbnail = explore_previews_request(props->owner->previews, &file);
   group = S_ISDIR(props->info.st_mode) ? "explore/icon/folder" : "explore/icon/file";

   if (thumbnail && elm_image_file_set(props->preview, thumbnail, NULL)) return;
   elm_image_file_set(props->preview, props->owner->theme, group);
}

static void explore_properties_submit(Explore_Properties *props, Explore_File_Action action);

static const char *
explore_properties_size(off_t size)
{
   static const char *const units[] = { "B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
   double scaled;
   unsigned int unit;
   int precision;

   if (size < 1024) return eina_slstr_printf("%jd B", (intmax_t)size);
   scaled = size;
   unit = 0;
   while (scaled >= 1024 && unit + 1 < EINA_C_ARRAY_LENGTH(units))
     {
        scaled /= 1024;
        unit++;
     }
   if (scaled >= 1023.5 && unit + 1 < EINA_C_ARRAY_LENGTH(units))
     {
        scaled /= 1024;
        unit++;
     }
   precision = scaled < 10 ? 2 : scaled < 100 ? 1 : 0;
   return eina_slstr_printf("%.*f %s (%jd bytes)", precision, scaled, units[unit], (intmax_t)size);
}

static void
explore_properties_done(void *context, void *data)
{
   unsigned int i;
   Explore_Properties *props;
   Explore_File_Operation *op;
   const char *type, *name, *owner, *group, *link;
   char modified[64] = "Unknown", accessed[64] = "Unknown";
   char *markup;
   struct tm time;

   props = context;
   op = data;

   if (op->error)
     {
        explore_properties_status_set(props, strerror(op->error));
        elm_object_disabled_set(props->rename, op->action == EXPLORE_FILE_INSPECT);
        elm_object_disabled_set(props->permissions, op->action == EXPLORE_FILE_INSPECT ||
                                S_ISLNK(props->info.st_mode));
        return;
     }
   if (op->action != EXPLORE_FILE_INSPECT)
     {
        explore_windows_refresh_parent(props->owner, op->path);
        if (op->destination)
          {
             free(props->path);
             props->path = op->destination;
             op->destination = NULL;
          }
        explore_properties_submit(props, EXPLORE_FILE_INSPECT);
        return;
     }

   props->info = op->info;
   free(props->thumbnail);
   props->thumbnail = op->thumbnail;
   props->thumbnail_ready = op->thumbnail_ready;
   op->thumbnail = NULL;
   explore_properties_preview(props);
   type = S_ISDIR(op->info.st_mode) ? "Folder" :
          S_ISLNK(op->info.st_mode) ? "Symbolic link" :
          S_ISREG(op->info.st_mode) ? "Regular file" : "Special file";
   if (localtime_r(&op->info.st_mtime, &time))
     strftime(modified, sizeof(modified), "%Y-%m-%d %H:%M:%S", &time);
   if (localtime_r(&op->info.st_atime, &time))
     strftime(accessed, sizeof(accessed), "%Y-%m-%d %H:%M:%S", &time);
   owner = op->owner ? op->owner : eina_slstr_printf("%ju", (uintmax_t)op->info.st_uid);
   group = op->group ? op->group : eina_slstr_printf("%ju", (uintmax_t)op->info.st_gid);
   link = op->link ? eina_slstr_printf("\nLink target: %s", op->link) : "";
   explore_properties_text(props->summary,
                           eina_slstr_printf("%s · %s\nOwner: %s · Group: %s\nModified: %s\nAccessed: %s%s",
                           type, explore_properties_size(op->info.st_size), owner, group,
                           modified, accessed, link));
   name = strrchr(props->path, '/');
   markup = elm_entry_utf8_to_markup(name ? name + 1 : props->path);
   elm_entry_entry_set(props->name, markup);
   free(markup);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_permission_bits); i++)
     {
        elm_check_state_set(props->permission[i], !!(op->info.st_mode & explore_permission_bits[i]));
        elm_object_disabled_set(props->permission[i], S_ISLNK(op->info.st_mode));
     }
   elm_object_disabled_set(props->rename, explore_transfers_busy(props->owner));
   elm_object_disabled_set(props->permissions, explore_transfers_busy(props->owner) ||
                           S_ISLNK(op->info.st_mode));
   explore_properties_status_set(props, "");
}

static void
explore_properties_submit(Explore_Properties *props, Explore_File_Action action)
{
   Explore_File_Operation *op;

   if (props->job) return;
   if (action != EXPLORE_FILE_INSPECT &&
       (explore_transfers_busy(props->owner) || explore_file_mutations_busy(props->owner)))
     {
        explore_properties_status_set(props, "Wait for pending file operations.");
        return;
     }
   op = explore_file_operation_new(props->path);
   if (!op)
     {
        explore_properties_status_set(props, "Could not allocate file operation");
        return;
     }
   op->info = props->info;
   op->action = action;
   if (action == EXPLORE_FILE_INSPECT)
     {
        const char *cache;

        cache = explore_previews_path(props->owner->previews);

        if (cache) op->cache = strdup(cache);
     }
   if (action == EXPLORE_FILE_RENAME)
     op->name = elm_entry_markup_to_utf8(elm_entry_entry_get(props->name));
   else if (action == EXPLORE_FILE_PERMISSIONS)
     {
        unsigned int i;
        op->mode = props->info.st_mode & (S_ISUID | S_ISGID | S_ISVTX);
        for (i = 0; i < EINA_C_ARRAY_LENGTH(explore_permission_bits); i++)
          if (elm_check_state_get(props->permission[i]))
            op->mode |= explore_permission_bits[i];
     }
   if (action != EXPLORE_FILE_INSPECT)
     {
        props->owner->property_mutations++;
        op->mutation_counter = &props->owner->property_mutations;
     }
   if (!explore_job_start(&props->job, explore_file_operation_run,
                          explore_properties_done, explore_file_operation_free, props, op))
     {
        explore_properties_status_set(props, "Could not start file operation");
        return;
     }
   elm_object_disabled_set(props->rename, EINA_TRUE);
   elm_object_disabled_set(props->permissions, EINA_TRUE);
   explore_properties_status_set(props, "");
}

static void
explore_properties_rename(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_properties_submit(data, EXPLORE_FILE_RENAME);
}

static void
explore_properties_permissions(void *data, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   explore_properties_submit(data, EXPLORE_FILE_PERMISSIONS);
}

static Evas_Object *
explore_properties_button(Explore_Properties *props, Evas_Object *box,
                          const char *label, Evas_Smart_Cb cb)
{
   Evas_Object *button;

   button = elm_button_add(box);

   elm_object_text_set(button, label);
   evas_object_smart_callback_add(button, "clicked", cb, props);
   elm_box_pack_end(box, button);
   evas_object_show(button);
   return button;
}

static void
explore_properties_frame(Explore_Properties *props)
{
   Explore_Window *owner = props->owner;
   Eina_Bool custom = elm_layout_data_get(owner->layout, "retro_artwork") != NULL;
   const char *style = custom ? "explore/detail" : "default";
   unsigned int i;

   if (elm_layout_data_get(props->layout, "custom_chrome"))
     elm_object_part_content_unset(props->layout, "explore.controls");
   elm_object_part_content_unset(props->layout, "explore.workspace");
   elm_layout_file_set(props->layout, props->owner->theme, "explore/details");
   explore_chrome_theme(props->window, props->layout, props->controls, props->owner->theme);
   elm_object_part_content_set(props->layout, "explore.workspace", props->body);
   evas_object_show(props->body);
   elm_object_style_set(props->scroller, custom ? "explore/rails" : "default");
   elm_object_style_set(props->name_caption, style);
   elm_object_style_set(props->summary, custom ? "explore/detail/wrap" : "default/left");
   evas_object_size_hint_weight_set(props->summary, custom ? EVAS_HINT_EXPAND : 0, 0);
   evas_object_size_hint_align_set(props->summary, custom ? EVAS_HINT_FILL : 0, .5);
   elm_object_style_set(props->status, style);
   elm_object_style_set(props->permissions_frame, style);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(props->role); i++)
     elm_object_style_set(props->role[i], style);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(props->permission); i++)
     elm_object_style_set(props->permission[i], style);
   explore_chrome_entry_style(props->name, owner->layout, !!owner->widget_theme);
   explore_properties_preview(props);
}

void
explore_properties_transfer_state(Explore_Window *window)
{
   const Eina_List *node;
   Evas_Object *details;
   Explore_Properties *props;
   Eina_Bool disabled;

   EINA_LIST_FOREACH(window->details, node, details)
     {
        props = evas_object_data_get(details, "explore.properties");
        disabled = explore_transfers_busy(window) || props->job || !props->info.st_mode;
        elm_object_disabled_set(props->rename, disabled);
        elm_object_disabled_set(props->permissions, disabled || S_ISLNK(props->info.st_mode));
     }
}

void
explore_properties_theme_update(Explore_Window *window)
{
   Eina_List *node;
   Evas_Object *details;

   EINA_LIST_FOREACH(window->details, node, details)
     {
        elm_object_theme_set(details, window->widget_theme);
        explore_properties_frame(evas_object_data_get(details, "explore.properties"));
     }
}

void
explore_properties_previews_update(Explore_Window *window)
{
   Eina_List *node;
   Evas_Object *details;

   EINA_LIST_FOREACH(window->details, node, details)
     {
        Explore_Properties *props;

        props = evas_object_data_get(details, "explore.properties");

        if (props->thumbnail) explore_properties_preview(props);
     }
}

void
explore_properties_show(Explore_Window *window, const char *path)
{
   Explore_Properties *props;
   Evas_Object *box, *scroller, *actions, *header;

   props = calloc(1, sizeof(*props));

   if (!props) return;
   props->owner = window;
   props->path = strdup(path);
   props->window = elm_win_add(window->win, "explore-details", ELM_WIN_BASIC);
   if (!props->path || !props->window)
     {
        if (props->window) evas_object_del(props->window);
        free(props->path);
        free(props);
        return;
     }
   window->details = eina_list_prepend(window->details, props->window);
   if (eina_list_data_get(window->details) != props->window)
     {
        evas_object_del(props->window);
        free(props->path);
        free(props);
        return;
     }
   elm_object_theme_set(props->window, window->widget_theme);
   elm_win_title_set(props->window, "Properties");
   elm_win_autodel_set(props->window, EINA_TRUE);
   evas_object_data_set(props->window, "explore.properties", props);
   evas_object_event_callback_add(props->window, EVAS_CALLBACK_DEL,
                                  explore_properties_deleted, props);
   props->layout = elm_layout_add(props->window);
   evas_object_size_hint_weight_set(props->layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(props->window, props->layout);
   props->controls = explore_chrome_add(props->window, props->layout);
   props->body = elm_box_add(props->layout);
   elm_box_padding_set(props->body, 0, 8);
   evas_object_size_hint_align_set(props->body, EVAS_HINT_FILL, EVAS_HINT_FILL);
   scroller = elm_scroller_add(props->body);
   props->scroller = scroller;
   elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_AUTO);
   evas_object_size_hint_weight_set(scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(props->body, scroller);
   evas_object_show(scroller);

   box = elm_box_add(scroller);
   props->fields = box;
   elm_box_padding_set(box, 0, 8);
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(box, EVAS_HINT_FILL, 0.0);
   header = elm_box_add(box);
   elm_box_horizontal_set(header, EINA_TRUE);
   elm_box_align_set(header, 0.0, 0.5);
   elm_box_padding_set(header, ELM_SCALE_SIZE(12), 0);
   evas_object_size_hint_align_set(header, EVAS_HINT_FILL, 0.5);
   elm_box_pack_end(box, header);
   evas_object_show(header);
   props->preview = elm_image_add(header);
   evas_object_size_hint_min_set(props->preview, ELM_SCALE_SIZE(78), ELM_SCALE_SIZE(78));
   evas_object_size_hint_max_set(props->preview, ELM_SCALE_SIZE(78), ELM_SCALE_SIZE(78));
   elm_box_pack_end(header, props->preview);
   evas_object_show(props->preview);
   props->summary = elm_label_add(header);
   elm_object_style_set(props->summary, "default/left");
   evas_object_size_hint_align_set(props->summary, 0, 0.5);
   elm_box_pack_end(header, props->summary);
   evas_object_show(props->summary);
   props->name = explore_properties_field(props, box, "Name");
   explore_properties_permissions_table(props, box);
   props->status = elm_label_add(box);
   evas_object_size_hint_align_set(props->status, 0, 0.5);
   elm_object_content_set(scroller, box);
   evas_object_show(box);

   actions = elm_box_add(props->body);
   elm_box_horizontal_set(actions, EINA_TRUE);
   elm_box_align_set(actions, 1.0, 0.5);
   elm_box_padding_set(actions, 6, 0);
   evas_object_size_hint_align_set(actions, EVAS_HINT_FILL, 0.5);
   elm_box_pack_end(props->body, actions);
   evas_object_show(actions);
   props->rename = explore_properties_button(props, actions, "Rename", explore_properties_rename);
   props->permissions = explore_properties_button(props, actions, "Set Permissions",
                                                   explore_properties_permissions);
   explore_properties_button(props, actions, "Close", explore_properties_close);
   elm_object_disabled_set(props->rename, EINA_TRUE);
   elm_object_disabled_set(props->permissions, EINA_TRUE);
   explore_properties_frame(props);
   evas_object_show(props->layout);
   evas_object_size_hint_min_set(props->window, ELM_SCALE_SIZE(330), ELM_SCALE_SIZE(240));
   evas_object_resize(props->window, ELM_SCALE_SIZE(365), ELM_SCALE_SIZE(350));
   explore_properties_submit(props, EXPLORE_FILE_INSPECT);
   evas_object_show(props->window);
}
