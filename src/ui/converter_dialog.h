#ifndef CONVERTER_DIALOG_H
#define CONVERTER_DIALOG_H

#include <gtk/gtk.h>
#include "core/app_settings.h"

void converter_dialog_show(GtkWindow *parent, const gchar *target_title,
                           const gchar *source_path, GPtrArray *items,
                           gboolean is_full_album, const AppSettings *settings);

#endif /* CONVERTER_DIALOG_H */
