#ifndef MPRIS_SERVICE_H
#define MPRIS_SERVICE_H

#include <glib.h>

typedef struct {
    void    (*on_raise)(gpointer user_data);
    void    (*on_quit)(gpointer user_data);
    void    (*on_play)(gpointer user_data);
    void    (*on_pause)(gpointer user_data);
    void    (*on_play_pause)(gpointer user_data);
    void    (*on_stop)(gpointer user_data);
    void    (*on_next)(gpointer user_data);
    void    (*on_previous)(gpointer user_data);
    void    (*on_seek_offset)(gdouble offset_sec, gpointer user_data);
    void    (*on_set_position)(gdouble position_sec, gpointer user_data);
    void    (*on_set_volume)(gdouble volume, gpointer user_data);
    gdouble (*get_position)(gpointer user_data);
} MprisCallbacks;

typedef struct _MprisService MprisService;

MprisService *mpris_service_create(const MprisCallbacks *callbacks, gpointer user_data);
void          mpris_service_update_playback_status(MprisService *ms, const gchar *status);
void          mpris_service_update_metadata(MprisService *ms, const gchar *title,
                                            const gchar *artist, const gchar *album,
                                            gint duration_sec, const gchar *cover_path);
void          mpris_service_update_volume(MprisService *ms, gdouble volume);
void          mpris_service_free(MprisService *ms);

#endif /* MPRIS_SERVICE_H */
