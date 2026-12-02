#ifndef TRACK_LIST_H
#define TRACK_LIST_H

#include <gtk/gtk.h>

typedef struct {
    gchar *title;
    gchar *artist;
    gchar *album;
    gchar *format;
    gint   track_num;
    gchar *genre;
    gint   year;
    gchar *duration;
    gchar *file_path;
} TrackInfo;

typedef struct {
    void (*on_selected)(const TrackInfo *info, gpointer user_data);
    void (*on_activated)(const TrackInfo *info, gpointer user_data);
    void (*on_convert_track)(const TrackInfo *info, gpointer user_data);
    void (*on_convert_album)(const gchar *album_name, const gchar *album_dir, gpointer user_data);
    void (*on_share_track)(const TrackInfo *info, gpointer user_data);
    void (*on_add_to_queue)(const TrackInfo *info, gpointer user_data);
    void (*on_play)(gpointer user_data);
    void (*on_pause)(gpointer user_data);
    void (*on_stop)(gpointer user_data);
    void (*on_prev)(gpointer user_data);
    void (*on_next)(gpointer user_data);
    void (*on_seek)(gdouble seconds, gpointer user_data);
    void (*on_volume_changed)(gdouble volume, gpointer user_data);
    void (*on_section_changed)(const gchar *section, gpointer user_data);
} TrackListCallbacks;

typedef struct {
    GtkWidget *container;
    GtkWidget *playback_revealer;
    GtkWidget *convert_album_btn;
    GtkWidget *pos_label;
    GtkWidget *dur_label;
    GtkWidget *progress_scale;
    GtkWidget *volume_button;
    GtkWidget *search_box;
    GtkWidget *search_entry;
    GtkWidget *stack;
    GtkWidget *list_box;
    gchar *current_album_name;
    gchar *current_album_dir;
    gboolean has_convertible_tracks;
    TrackListCallbacks callbacks;
    gpointer user_data;
} TrackList;

TrackList *track_list_create(const TrackListCallbacks *callbacks, gpointer user_data);
void       track_list_set_search_visible(TrackList *tl, gboolean visible);
void       track_list_clear(TrackList *tl);
void       track_list_show_welcome(TrackList *tl);
void       track_list_begin_album(TrackList *tl, const gchar *album_name, const gchar *album_dir);
void       track_list_add_track(TrackList *tl, const TrackInfo *info);
void       track_list_update_selected(TrackList *tl, const TrackInfo *info);
void       track_list_set_progress(TrackList *tl, gdouble pos_sec, gdouble dur_sec);
TrackInfo *track_list_get_selected(TrackList *tl);
TrackInfo *track_list_select_relative(TrackList *tl, gint delta);
void       track_list_free(TrackList *tl);
void       track_info_clear(TrackInfo *info);
TrackInfo *track_info_copy(const TrackInfo *src);

#endif /* TRACK_LIST_H */
