#ifndef PREFERENCES_DIALOG_H
#define PREFERENCES_DIALOG_H

#include <gtk/gtk.h>
#include "core/app_settings.h"

gboolean preferences_dialog_show(GtkWindow *parent, AppSettings *settings);

#endif /* PREFERENCES_DIALOG_H */
