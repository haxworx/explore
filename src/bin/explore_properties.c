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
#include "explore_i18n.h"

typedef enum
{
   DETAIL_NAME,
   DETAIL_LOCATION,
   DETAIL_TYPE,
   DETAIL_SIZE,
   DETAIL_OWNER,
   DETAIL_GROUP,
   DETAIL_MODIFIED,
   DETAIL_ACCESSED,
   DETAIL_LINK,
   DETAIL_COUNT
} Explore_Detail_Field;

typedef struct
{
   Explore_Window *owner;
   Evas_Object *window, *layout, *controls, *body, *preview, *footer, *actions;
   Evas_Object *name, *status, *rename, *permissions;
   Evas_Object *general, *general_table;
   Evas_Object *caption[DETAIL_COUNT], *value[DETAIL_COUNT];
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

static void
explore_properties_general(Explore_Properties *props, Evas_Object *box)
{
   static const char *const labels[DETAIL_COUNT] = {
      N_("Name"), N_("Location"), N_("File Type"), N_("Size"), N_("Owner"), N_("Group"),
      N_("Last Modified"), N_("Last Accessed"), N_("Link Target")
   };
   unsigned int i;

   props->general = elm_frame_add(box);
   props->general_table = elm_table_add(props->general);
   elm_object_text_set(props->general, _("General"));
   elm_table_padding_set(props->general_table, ELM_SCALE_SIZE(12), ELM_SCALE_SIZE(4));
   elm_table_align_set(props->general_table, 0, 0);
   for (i = 0; i < DETAIL_COUNT; i++)
     {
        Evas_Object *caption = elm_label_add(props->general_table);
        Evas_Object *entry = elm_entry_add(props->general_table);

        props->caption[i] = caption;
        props->value[i] = entry;
        elm_object_text_set(caption, _(labels[i]));
        evas_object_size_hint_align_set(caption, 0, .5);
        elm_entry_single_line_set(entry, EINA_TRUE);
        elm_entry_scrollable_set(entry, EINA_TRUE);
        elm_entry_editable_set(entry, i == DETAIL_NAME);
        evas_object_size_hint_weight_set(entry, EVAS_HINT_EXPAND, 0);
        evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, .5);

        if (i == DETAIL_LINK) continue;
        elm_table_pack(props->general_table, caption, 0, i, 1, 1);
        elm_table_pack(props->general_table, entry, 1, i, 1, 1);
        evas_object_show(caption);
        evas_object_show(entry);
     }

   props->name = props->value[DETAIL_NAME];
   elm_object_content_set(props->general, props->general_table);
   evas_object_show(props->general_table);
   evas_object_size_hint_weight_set(props->general, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(props->general, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(box, props->general);
   evas_object_show(props->general);
}

static void
explore_properties_value_set(Explore_Properties *props, Explore_Detail_Field field, const char *text)
{
   char *markup = elm_entry_utf8_to_markup(text);

   elm_entry_entry_set(props->value[field], markup);
   free(markup);
}

static void
explore_properties_link_set(Explore_Properties *props, const char *target)
{
   Evas_Object *caption = props->caption[DETAIL_LINK];
   Evas_Object *entry = props->value[DETAIL_LINK];

   if (target)
     {
        explore_properties_value_set(props, DETAIL_LINK, target);
        if (evas_object_visible_get(entry)) return;
        elm_table_pack(props->general_table, caption, 0, DETAIL_LINK, 1, 1);
        elm_table_pack(props->general_table, entry, 1, DETAIL_LINK, 1, 1);
        evas_object_show(caption);
        evas_object_show(entry);
     }
   else if (evas_object_visible_get(entry))
     {
        elm_table_unpack(props->general_table, caption);
        elm_table_unpack(props->general_table, entry);
        evas_object_hide(caption);
        evas_object_hide(entry);
     }
}

static const mode_t explore_permission_bits[] = {
   S_IRUSR, S_IWUSR, S_IXUSR, S_IRGRP, S_IWGRP, S_IXGRP, S_IROTH, S_IWOTH, S_IXOTH
};

static void
explore_properties_permissions_table(Explore_Properties *props, Evas_Object *box)
{
   unsigned int row;
   static const char *roles[] = { N_("Owner"), N_("Group"), N_("Others") };
   static const char *rights[] = { N_("Read"), N_("Write"), N_("Execute") };
   Evas_Object *frame;
   Evas_Object *table;

   frame = elm_frame_add(box);
   props->permissions_frame = frame;
   table = elm_table_add(frame);

   elm_object_text_set(frame, _("Permissions"));
   elm_table_padding_set(table, ELM_SCALE_SIZE(12), ELM_SCALE_SIZE(4));
   elm_table_align_set(table, 0, 0);
   for (row = 0; row < EINA_C_ARRAY_LENGTH(roles); row++)
     {
        unsigned int col;
        Evas_Object *label;

        label = elm_label_add(table);
        props->role[row] = label;

        elm_object_text_set(label, _(roles[row]));
        evas_object_size_hint_weight_set(label, EVAS_HINT_EXPAND, 0);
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
             elm_object_text_set(check, _(rights[col]));
             elm_object_disabled_set(check, EINA_TRUE);
             evas_object_size_hint_weight_set(check, EVAS_HINT_EXPAND, 0);
             evas_object_size_hint_align_set(check, 0.0, 0.5);
             elm_table_pack(table, check, col + 1, row, 1, 1);
             evas_object_show(check);
          }
     }
   elm_object_content_set(frame, table);
   evas_object_show(table);
   evas_object_size_hint_weight_set(frame, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(frame, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(box, frame);
   evas_object_show(frame);
}

static void
explore_properties_preview(Explore_Properties *props)
{
   Explore_File file;
   const char *thumbnail;
   Eina_Bool directory = S_ISDIR(props->info.st_mode);

   file = (Explore_File){ .path = props->path, .thumbnail = props->thumbnail,
                         .thumbnail_ready = props->thumbnail_ready };

   thumbnail = explore_previews_request(props->owner->previews, &file);

   if (thumbnail && elm_image_file_set(props->preview, thumbnail, NULL)) return;
   if (props->owner->widget_theme)
     elm_image_file_set(props->preview, props->owner->theme,
                        directory ? "explore/icon/folder" : "explore/icon/file");
   else if (!elm_icon_standard_set(props->preview, directory ? "folder" : "text-x-generic") && !directory)
     elm_icon_standard_set(props->preview, "file");
}

static void explore_properties_submit(Explore_Properties *props, Explore_File_Action action);

static const char *
explore_properties_size(uintmax_t size)
{
   static const char *const units[] = { "B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
   double scaled;
   unsigned int unit;
   int precision;

   if (size < 1024) return eina_slstr_printf("%ju B", size);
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
   return eina_slstr_printf(_("%.*f %s (%ju bytes)"), precision, scaled, units[unit], size);
}

static void
explore_properties_done(void *context, void *data)
{
   unsigned int i;
   Explore_Properties *props;
   Explore_File_Operation *op;
   const char *type, *name, *location, *owner, *group, *size;
   char modified[96] = {0}, accessed[96] = {0};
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
   type = S_ISDIR(op->info.st_mode) ? _("Folder") :
          S_ISLNK(op->info.st_mode) ? _("Symbolic link") :
          S_ISREG(op->info.st_mode) ? _("Regular file") : _("Special file");
   if (localtime_r(&op->info.st_mtime, &time))
     strftime(modified, sizeof(modified), "%x %X", &time);
   if (localtime_r(&op->info.st_atime, &time))
     strftime(accessed, sizeof(accessed), "%x %X", &time);
   owner = op->owner ? op->owner : eina_slstr_printf("%ju", (uintmax_t)op->info.st_uid);
   group = op->group ? op->group : eina_slstr_printf("%ju", (uintmax_t)op->info.st_gid);
   if (S_ISDIR(op->info.st_mode))
     {
        /* stat reports allocated storage in 512-byte units on Linux. */
        uintmax_t blocks = op->info.st_blocks;

        elm_object_text_set(props->caption[DETAIL_SIZE], _("Directory Storage"));
        size = op->info.st_blocks >= 0 && blocks <= UINTMAX_MAX / 512 ?
               explore_properties_size(blocks * 512) : _("Unknown");
     }
   else
     {
        elm_object_text_set(props->caption[DETAIL_SIZE], _("Size"));
        size = op->info.st_size >= 0 ? explore_properties_size(op->info.st_size) : _("Unknown");
     }

   name = strrchr(props->path, '/');
   location = (name && name > props->path) ?
              eina_slstr_printf("%.*s", (int)(name - props->path), props->path) : "/";
   explore_properties_value_set(props, DETAIL_NAME, name && name[1] ? name + 1 : props->path);
   explore_properties_value_set(props, DETAIL_LOCATION, location);
   explore_properties_value_set(props, DETAIL_TYPE, type);
   explore_properties_value_set(props, DETAIL_SIZE, size);
   explore_properties_value_set(props, DETAIL_OWNER, owner);
   explore_properties_value_set(props, DETAIL_GROUP, group);
   explore_properties_value_set(props, DETAIL_MODIFIED, modified[0] ? modified : _("Unknown"));
   explore_properties_value_set(props, DETAIL_ACCESSED, accessed[0] ? accessed : _("Unknown"));
   explore_properties_link_set(props, op->link);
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
        explore_properties_status_set(props, _("Wait for pending file operations."));
        return;
     }
   op = explore_file_operation_new(props->path);
   if (!op)
     {
        explore_properties_status_set(props, _("Could not allocate file operation"));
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
        explore_properties_status_set(props, _("Could not start file operation"));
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
   evas_object_size_hint_align_set(button, EVAS_HINT_FILL, EVAS_HINT_FILL);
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
   if (elm_layout_data_get(props->layout, "custom_chrome"))
     elm_object_part_text_set(props->layout, "title", _("File Details"));
   elm_object_part_content_set(props->layout, "explore.workspace", props->body);
   evas_object_show(props->body);
   elm_layout_content_unset(props->footer, "explore.buttons");
   elm_layout_file_set(props->footer, owner->theme, "explore/chooser_footer");
   elm_layout_content_set(props->footer, "explore.buttons", props->actions);
   elm_object_style_set(props->scroller, custom ? "explore/rails" : "default");
   elm_object_style_set(props->general, style);
   for (i = 0; i < DETAIL_COUNT; i++)
     {
        elm_object_style_set(props->caption[i], custom ? style : "default/left");
        explore_chrome_entry_style(props->value[i], owner->layout, !!owner->widget_theme);
     }
   elm_object_style_set(props->status, style);
   elm_object_style_set(props->permissions_frame, style);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(props->role); i++)
     elm_object_style_set(props->role[i], style);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(props->permission); i++)
     elm_object_style_set(props->permission[i], style);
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
   Evas_Object *box, *scroller, *actions;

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
   elm_win_title_set(props->window, _("Properties"));
   elm_win_autodel_set(props->window, EINA_TRUE);
   evas_object_data_set(props->window, "explore.properties", props);
   evas_object_event_callback_add(props->window, EVAS_CALLBACK_DEL,
                                  explore_properties_deleted, props);
   props->layout = elm_layout_add(props->window);
   evas_object_size_hint_weight_set(props->layout, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(props->layout, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_win_resize_object_add(props->window, props->layout);
   props->controls = explore_chrome_add(props->window, props->layout);
   props->body = elm_box_add(props->layout);
   elm_box_padding_set(props->body, 0, ELM_SCALE_SIZE(8));
   evas_object_size_hint_weight_set(props->body, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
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
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(8));
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(box, EVAS_HINT_FILL, 0.0);
   props->preview = elm_icon_add(box);
   evas_object_size_hint_min_set(props->preview, ELM_SCALE_SIZE(72), ELM_SCALE_SIZE(72));
   /* Center the icon at its minimum width without capping the scroller content. */
   evas_object_size_hint_align_set(props->preview, .5, .5);
   evas_object_size_hint_max_set(props->preview, -1, ELM_SCALE_SIZE(72));
   elm_box_pack_end(box, props->preview);
   evas_object_show(props->preview);
   explore_properties_general(props, box);
   explore_properties_permissions_table(props, box);
   props->status = elm_label_add(box);
   evas_object_size_hint_align_set(props->status, 0, 0.5);
   elm_object_content_set(scroller, box);
   evas_object_show(box);

   props->footer = elm_layout_add(props->body);
   evas_object_size_hint_weight_set(props->footer, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(props->footer, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(props->body, props->footer);
   evas_object_show(props->footer);
   actions = elm_box_add(props->footer);
   props->actions = actions;
   elm_box_horizontal_set(actions, EINA_TRUE);
   elm_box_align_set(actions, 1.0, 0.5);
   elm_box_padding_set(actions, ELM_SCALE_SIZE(5), 0);
   evas_object_show(actions);
   props->rename = explore_properties_button(props, actions, _("Rename"), explore_properties_rename);
   props->permissions = explore_properties_button(props, actions, _("Set Permissions"),
                                                   explore_properties_permissions);
   explore_properties_button(props, actions, _("Close"), explore_properties_close);
   elm_object_disabled_set(props->rename, EINA_TRUE);
   elm_object_disabled_set(props->permissions, EINA_TRUE);
   explore_properties_frame(props);
   evas_object_show(props->layout);
   evas_object_size_hint_min_set(props->window, ELM_SCALE_SIZE(330), ELM_SCALE_SIZE(240));
   evas_object_resize(props->window, ELM_SCALE_SIZE(410), ELM_SCALE_SIZE(520));
   explore_properties_submit(props, EXPLORE_FILE_INSPECT);
   evas_object_show(props->window);
}
