#ifndef COVER_PANE_H
#define COVER_PANE_H

#include <gtk/gtk.h>
#include "core/audio_engine.h"

typedef struct {
    GtkWidget *container;
    GtkWidget *now_playing_label;
    GtkWidget *cover_event_box;
    GtkWidget *cover_image;
    GtkWidget *album_title_label;
    GtkWidget *album_meta_label;
    GtkWidget *change_cover_btn;
    GtkWidget *spectrum_area;
    GtkWidget *vu_area;
    gchar *current_dir_path;
    gchar *current_cover_path;
    gchar *current_album_name;
    gint current_track_count;

    gdouble spec_bars[AUDIO_SPECTRUM_BANDS];
    gdouble spec_peaks[AUDIO_SPECTRUM_BANDS];
    gdouble vu_left;
    gdouble vu_right;
    gdouble vu_left_peak;
    gdouble vu_right_peak;
    guint decay_timer_id;
} CoverPane;

CoverPane   *cover_pane_create(void);
void         cover_pane_load_for_folder(CoverPane *cp, const gchar *dir_path,
                                        const gchar *album_name, gint track_count);
void         cover_pane_set_now_playing(CoverPane *cp, const gchar *text);
const gchar *cover_pane_get_current_cover_path(const CoverPane *cp);
void         cover_pane_update_spectrum(CoverPane *cp, const gdouble *levels, gint num_bands);
void         cover_pane_update_vu(CoverPane *cp, gdouble left_norm, gdouble right_norm);
void         cover_pane_reset_meters(CoverPane *cp);
void         cover_pane_free(CoverPane *cp);

#endif /* COVER_PANE_H */
