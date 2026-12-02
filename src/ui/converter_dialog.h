#ifndef CONVERTER_DIALOG_H
#define CONVERTER_DIALOG_H

#include <gtk/gtk.h>

void converter_dialog_show(GtkWindow *parent, const gchar *target_title,
                           const gchar *source_path, gboolean is_full_album);

#endif /* CONVERTER_DIALOG_H */
