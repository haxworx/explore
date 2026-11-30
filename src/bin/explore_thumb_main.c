#define _GNU_SOURCE
#include <Ecore.h>
#include <Ecore_File.h>
#include <Ethumb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "explore_thumbnail.h"

typedef struct
{
   const char *source, *target;
   char *temporary;
   int result;
   Eina_Bool finished;
} Explore_Thumb_Output;

static void
explore_thumb_finished(void *data, Ethumb *thumb EINA_UNUSED, Eina_Bool success)
{
   Explore_Thumb_Output *output;
   struct stat info;
   char *directory;
   char *expected;

   output = data;
   directory = strdup(output->target);
   expected = NULL;

   if (directory && success && !stat(output->source, &info))
     {
        *strrchr(directory, '/') = '\0';
        expected = explore_thumbnail_key(directory, output->source, &info);
        if (expected && !strcmp(output->target, expected) &&
            !rename(output->temporary, output->target))
          output->result = EXIT_SUCCESS;
     }
   free(expected);
   free(directory);
   output->finished = EINA_TRUE;
   ecore_main_loop_quit();
}

static Eina_Bool
explore_thumb_stop(void *data EINA_UNUSED, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_DONE;
}

int
main(int argc, char **argv)
{
   Explore_Thumb_Output output;
   struct stat info;
   Ethumb *thumb;
   Ecore_Event_Handler *stop;
   char *directory, *expected;
   int fd;

   output = (Explore_Thumb_Output){ .result = EXIT_FAILURE };
   thumb = NULL;
   stop = NULL;
   directory = NULL;
   expected = NULL;
   if (argc != 3 || argv[1][0] != '/' || argv[2][0] != '/')
     {
        fprintf(stderr, "Usage: express_thumb ABSOLUTE_SOURCE ABSOLUTE_CACHE_FILE\n");
        return EXIT_FAILURE;
     }
   output.source = argv[1];
   output.target = argv[2];
   if (stat(output.source, &info) || !explore_thumbnail_supported(output.source, &info))
     return EXIT_FAILURE;

   directory = strdup(output.target);
   if (!directory) return EXIT_FAILURE;
   *strrchr(directory, '/') = '\0';
   expected = explore_thumbnail_key(directory, output.source, &info);
   if (!expected || strcmp(expected, output.target))
     goto end;
   if (!access(output.target, R_OK))
     {
        output.result = EXIT_SUCCESS;
        goto end;
     }

   if (!ethumb_init()) goto end;
   thumb = ethumb_new();
   if (!thumb || !ethumb_file_set(thumb, output.source, NULL)) goto shutdown;
   stop = ecore_event_handler_add(ECORE_EVENT_SIGNAL_EXIT, explore_thumb_stop, NULL);
   if ((!ecore_file_is_dir(directory) && !ecore_file_mkpath(directory) &&
        !ecore_file_is_dir(directory)) ||
       asprintf(&output.temporary, "%s/.express-XXXXXX.png", directory) < 0)
     {
        output.temporary = NULL;
        goto shutdown;
     }
   fd = mkstemps(output.temporary, 4);
   if (fd < 0) goto shutdown;
   close(fd);
   ethumb_thumb_size_set(thumb, 320, 320);
   ethumb_thumb_aspect_set(thumb, ETHUMB_THUMB_KEEP_ASPECT);
   ethumb_thumb_format_set(thumb, ETHUMB_THUMB_FDO);
   ethumb_thumb_path_set(thumb, output.temporary, NULL);
   if (ethumb_generate(thumb, explore_thumb_finished, &output, NULL) && !output.finished)
     ecore_main_loop_begin();

shutdown:
   if (stop) ecore_event_handler_del(stop);
   if (thumb) ethumb_free(thumb);
   ethumb_shutdown();
end:
   if (output.temporary)
     {
        unlink(output.temporary);
        free(output.temporary);
     }
   free(expected);
   free(directory);
   return output.result;
}
