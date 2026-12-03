#ifndef TRACK_LIST_H
#define TRACK_LIST_H

#include <gtk/gtk.h>

typedef enum {
    TRACK_VIEW_COLLECTION = 0,
    TRACK_VIEW_PLAYLISTS,
    TRACK_VIEW_QUEUE,
    TRACK_VIEW_HISTORY
} TrackViewMode;

typedef enum {
    REPEAT_MODE_NONE = 0,
    REPEAT_MODE_ALBUM,
    REPEAT_MODE_TRACK,
    REPEAT_MODE_COUNT
} RepeatMode;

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
    void (*on_add_to_playlist)(const TrackInfo *info, gpointer user_data);
    void (*on_enqueue_track)(const TrackInfo *info, gpointer user_data);
    void (*on_remove_row)(gint row_index, const TrackInfo *info, gpointer user_data);
    void (*on_clear_active_list)(gpointer user_data);
    void (*on_playlist_selected)(const gchar *playlist_name, gpointer user_data);
    void (*on_new_playlist_clicked)(gpointer user_data);
    void (*on_delete_playlist_clicked)(const gchar *playlist_name, gpointer user_data);
    void (*on_play)(gpointer user_data);
    void (*on_pause)(gpointer user_data);
    void (*on_stop)(gpointer user_data);
    void (*on_prev)(gpointer user_data);
    void (*on_next)(gpointer user_data);
    void (*on_shuffle_toggled)(gboolean enabled, gpointer user_data);
    void (*on_repeat_changed)(RepeatMode mode, gpointer user_data);
    void (*on_seek)(gdouble seconds, gpointer user_data);
    void (*on_volume_changed)(gdouble volume, gpointer user_data);
    void (*on_view_mode_changed)(TrackViewMode mode, gpointer user_data);
} TrackListCallbacks;

typedef struct {
    GtkWidget *container;
    GtkWidget *tab_collection;
    GtkWidget *tab_playlists;
    GtkWidget *tab_queue;
    GtkWidget *tab_history;
    GtkWidget *playlist_bar;
    GtkWidget *playlist_combo;
    GtkWidget *del_playlist_btn;
    GtkWidget *aux_bar;
    GtkWidget *aux_info_label;
    GtkWidget *aux_clear_btn;
    GtkWidget *playback_revealer;
    GtkWidget *shuffle_btn;
    GtkWidget *repeat_btn;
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
    TrackViewMode view_mode;
    RepeatMode repeat_mode;
    gboolean suppress_signals;
    TrackListCallbacks callbacks;
    gpointer user_data;
} TrackList;

TrackList *track_list_create(const TrackListCallbacks *callbacks, gpointer user_data);
void       track_list_set_search_visible(TrackList *tl, gboolean visible);
void       track_list_set_view_mode(TrackList *tl, TrackViewMode mode);
void       track_list_set_playlists(TrackList *tl, GPtrArray *names, const gchar *select_name);
gchar     *track_list_get_selected_playlist(TrackList *tl);
void       track_list_set_aux_status(TrackList *tl, const gchar *info_text, gboolean can_clear);
void       track_list_clear(TrackList *tl);
void       track_list_show_welcome(TrackList *tl);
void       track_list_begin_album(TrackList *tl, const gchar *album_name, const gchar *album_dir);
void       track_list_add_track(TrackList *tl, const TrackInfo *info);
void       track_list_update_selected(TrackList *tl, const TrackInfo *info);
GPtrArray *track_list_get_all_tracks(TrackList *tl);
void       track_list_update_all_tracks(TrackList *tl, GPtrArray *updated_tracks);
void       track_list_set_progress(TrackList *tl, gdouble pos_sec, gdouble dur_sec);
TrackInfo *track_list_get_selected(TrackList *tl);
void       track_list_select_by_path(TrackList *tl, const gchar *file_path);
TrackInfo *track_list_select_relative(TrackList *tl, gint delta);
void       track_list_free(TrackList *tl);
void       track_info_clear(TrackInfo *info);
void       track_info_free(TrackInfo *info);
TrackInfo *track_info_copy(const TrackInfo *src);

#endif /* TRACK_LIST_H */
