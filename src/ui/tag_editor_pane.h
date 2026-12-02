#ifndef TAG_EDITOR_PANE_H
#define TAG_EDITOR_PANE_H

#include <gtk/gtk.h>
#include "ui/track_list.h"

typedef void (*TagsSavedCb)(const TrackInfo *updated_info, gpointer user_data);

typedef struct {
    GtkWidget *container; /* GtkRevealer colocado al pie del panel central */
    GtkWidget *title_entry;
    GtkWidget *artist_entry;
    GtkWidget *album_entry;
    GtkWidget *track_spin;
    GtkWidget *genre_combo;
    GtkWidget *year_spin;
    GtkWidget *save_button;
    TagsSavedCb on_save;
    gpointer user_data;
} TagEditorPane;

TagEditorPane *tag_editor_pane_create(TagsSavedCb on_save, gpointer user_data);
void tag_editor_pane_load_track(TagEditorPane *tep, const TrackInfo *info);
void tag_editor_pane_set_visible(TagEditorPane *tep, gboolean visible);
void tag_editor_pane_free(TagEditorPane *tep);

#endif /* TAG_EDITOR_PANE_H */
