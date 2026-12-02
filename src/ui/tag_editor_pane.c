#include "ui/tag_editor_pane.h"

static void on_save_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TagEditorPane *tep = (TagEditorPane *)data;

    TrackInfo updated = {0};
    updated.title     = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->title_entry)));
    updated.artist    = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->artist_entry)));
    updated.album     = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->album_entry)));
    updated.track_num = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tep->track_spin));
    updated.genre     = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(tep->genre_combo));
    updated.year      = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tep->year_spin));

    if (tep->on_save != NULL) {
        tep->on_save(&updated, tep->user_data);
    }

    track_info_clear(&updated);
}

TagEditorPane *tag_editor_pane_create(TagsSavedCb on_save, gpointer user_data)
{
    TagEditorPane *tep = g_new0(TagEditorPane, 1);
    tep->on_save = on_save;
    tep->user_data = user_data;

    tep->container = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(tep->container),
                                     GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
    gtk_revealer_set_reveal_child(GTK_REVEALER(tep->container), FALSE);

    GtkWidget *frame = gtk_frame_new("Editor de etiquetas del álbum / pista");
    gtk_widget_set_margin_start(frame, 6);
    gtk_widget_set_margin_end(frame, 6);
    gtk_widget_set_margin_bottom(frame, 6);

    GtkWidget *grid = gtk_grid_new();
    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);

    tep->title_entry  = gtk_entry_new();
    tep->artist_entry = gtk_entry_new();
    tep->album_entry  = gtk_entry_new();
    tep->track_spin   = gtk_spin_button_new_with_range(0, 999, 1);
    tep->year_spin    = gtk_spin_button_new_with_range(0, 2100, 1);

    tep->genre_combo = gtk_combo_box_text_new_with_entry();
    const gchar *genres[] = { "", "Rock", "Blues", "Pop", "Jazz", "Clásica", "Electrónica", "Folk" };
    for (gsize i = 0; i < G_N_ELEMENTS(genres); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tep->genre_combo), genres[i]);
    }

    gtk_widget_set_hexpand(tep->title_entry, TRUE);
    gtk_widget_set_hexpand(tep->artist_entry, TRUE);
    gtk_widget_set_hexpand(tep->album_entry, TRUE);

    /* Distribución horizontal en 2 filas para aprovechar el ancho inferior central */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Pista:"),   0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->title_entry,          1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Artista:"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->artist_entry,         3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("N°:"),      4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->track_spin,           5, 0, 1, 1);

    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Álbum:"),   0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->album_entry,          1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Género:"),  2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->genre_combo,          3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Año:"),     4, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), tep->year_spin,            5, 1, 1, 1);

    tep->save_button = gtk_button_new_with_label("Guardar etiquetas");
    g_signal_connect(tep->save_button, "clicked", G_CALLBACK(on_save_clicked), tep);
    gtk_grid_attach(GTK_GRID(grid), tep->save_button, 6, 0, 1, 2);

    gtk_container_add(GTK_CONTAINER(frame), grid);
    gtk_container_add(GTK_CONTAINER(tep->container), frame);
    return tep;
}

void tag_editor_pane_load_track(TagEditorPane *tep, const TrackInfo *info)
{
    if (tep == NULL || info == NULL) return;

    gtk_entry_set_text(GTK_ENTRY(tep->title_entry),  info->title  ? info->title  : "");
    gtk_entry_set_text(GTK_ENTRY(tep->artist_entry), info->artist ? info->artist : "");
    gtk_entry_set_text(GTK_ENTRY(tep->album_entry),  info->album  ? info->album  : "");
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(tep->track_spin), info->track_num);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(tep->year_spin),  info->year);

    GtkWidget *combo_entry = gtk_bin_get_child(GTK_BIN(tep->genre_combo));
    if (GTK_IS_ENTRY(combo_entry)) {
        gtk_entry_set_text(GTK_ENTRY(combo_entry), info->genre ? info->genre : "");
    }
}

void tag_editor_pane_set_visible(TagEditorPane *tep, gboolean visible)
{
    if (tep != NULL && tep->container != NULL) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(tep->container), visible);
    }
}

void tag_editor_pane_free(TagEditorPane *tep)
{
    g_free(tep);
}
