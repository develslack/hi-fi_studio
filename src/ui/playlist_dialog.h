#ifndef PLAYLIST_DIALOG_H
#define PLAYLIST_DIALOG_H

#include <gtk/gtk.h>
#include "core/playlist_manager.h"

gchar *playlist_dialog_show_create(GtkWindow *parent, PlaylistManager *pm);
gchar *playlist_dialog_show_add_track(GtkWindow *parent, PlaylistManager *pm,
                                      const gchar *track_title, const gchar *file_path);

#endif /* PLAYLIST_DIALOG_H */
