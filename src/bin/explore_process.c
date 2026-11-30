#include "explore_process.h"

Ecore_Exe *
explore_process_run(const char *const *arguments, Ecore_Exe_Flags flags)
{
   Eina_Strbuf *command = eina_strbuf_new();
   Ecore_Exe *process = NULL;
   Eina_Bool ok;

   if (!command) return NULL;
   ok = eina_strbuf_append(command, "exec");
   for (; ok && *arguments; arguments++)
     {
        ok = eina_strbuf_append(command, " '");
        for (const char *p = *arguments; ok && *p; p++)
          ok = *p == '\'' ? eina_strbuf_append(command, "'\\''") :
                           eina_strbuf_append_char(command, *p);
        if (ok) ok = eina_strbuf_append_char(command, '\'');
     }
   if (ok)
     process = ecore_exe_pipe_run(eina_strbuf_string_get(command),
                                  flags | ECORE_EXE_USE_SH, NULL);
   eina_strbuf_free(command);
   return process;
}
