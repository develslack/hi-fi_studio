#ifndef PLAYLIST_MANAGER_H
#define PLAYLIST_MANAGER_H

#include <glib.h>

typedef struct _PlaylistManager PlaylistManager;

PlaylistManager *playlist_manager_create(void);
void             playlist_manager_free(PlaylistManager *pm);

GPtrArray       *playlist_manager_get_names(PlaylistManager *pm);
gint             playlist_manager_get_count(PlaylistManager *pm);
gboolean         playlist_manager_exists(PlaylistManager *pm, const gchar *name);

gboolean         playlist_manager_create_list(PlaylistManager *pm, const gchar *name,
                                              gchar **error_msg);
gboolean         playlist_manager_delete_list(PlaylistManager *pm, const gchar *name,
                                              gchar **error_msg);

gboolean         playlist_manager_add_track(PlaylistManager *pm, const gchar *name,
                                            const gchar *file_path, gchar **error_msg);
gboolean         playlist_manager_remove_track_at(PlaylistManager *pm, const gchar *name,
                                                  gint index, gchar **error_msg);
GPtrArray       *playlist_manager_get_tracks(PlaylistManager *pm, const gchar *name);

#endif /* PLAYLIST_MANAGER_H */
