#ifndef COVER_PANE_H
#define COVER_PANE_H

#include <gtk/gtk.h>

typedef struct {
    GtkWidget *container;
    GtkWidget *now_playing_label;
    GtkWidget *cover_image;
    GtkWidget *album_title_label;
    GtkWidget *album_meta_label;
} CoverPane;

CoverPane *cover_pane_create(void);
void cover_pane_load_for_folder(CoverPane *cp, const gchar *dir_path,
                                const gchar *album_name, gint track_count);
void cover_pane_set_now_playing(CoverPane *cp, const gchar *text);
void cover_pane_free(CoverPane *cp);

#endif /* COVER_PANE_H */
