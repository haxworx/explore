#ifndef EXPLORE_I18N_H
#define EXPLORE_I18N_H

#include "explore_config.h"

#define EXPLORE_GETTEXT_DOMAIN "explore"
#define N_(message) message

#if EXPLORE_HAVE_GETTEXT
#include <libintl.h>

#define _(message) dgettext(EXPLORE_GETTEXT_DOMAIN, message)
#define P_(one, many, count) dngettext(EXPLORE_GETTEXT_DOMAIN, one, many, count)
#else
#define _(message) (message)
#define P_(one, many, count) ((count) == 1 ? (one) : (many))
#endif

#endif
