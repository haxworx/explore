#define _GNU_SOURCE
#include "explore_thumbnail.h"

#include <Eina.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>

int
explore_thumbnail_supported(const char *path, const struct stat *info)
{
   unsigned int i;
   static const char *extensions[] = {
      ".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".tif", ".tiff",
      ".avif", ".heic", ".jxl"
   };
   const char *extension;

   extension = strrchr(path, '.');

   if (!S_ISREG(info->st_mode) || !extension) return 0;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(extensions); i++)
     if (!strcasecmp(extension, extensions[i])) return 1;
   return 0;
}

char *
explore_thumbnail_key(const char *directory, const char *source, const struct stat *info)
{
   unsigned int i;
   unsigned char hash[20];
   char hex[41], *identity, *path;
   int length;

   length = asprintf(&identity, "%ju:%ju:%jd:%jd:%ld:%jd:%ld:%s",
                     (uintmax_t)info->st_dev, (uintmax_t)info->st_ino,
                     (intmax_t)info->st_size, (intmax_t)info->st_mtim.tv_sec,
                     info->st_mtim.tv_nsec, (intmax_t)info->st_ctim.tv_sec,
                     info->st_ctim.tv_nsec, source);
   if (length < 0) return NULL;
   /* eina_sha1 requires a positive buffer size. */
   eina_sha1((const unsigned char *)identity, length, hash);
   free(identity);
   for (i = 0; i < sizeof(hash); i++)
     snprintf(hex + i * 2, 3, "%02x", hash[i]);
   if (asprintf(&path, "%s/%s.png", directory, hex) < 0) return NULL;
   return path;
}
