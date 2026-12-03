#include "ui/tag_editor_pane.h"

static void collect_editor_values(TagEditorPane *tep, TrackInfo *out)
{
    out->title     = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->title_entry)));
    out->artist    = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->artist_entry)));
    out->album     = g_strdup(gtk_entry_get_text(GTK_ENTRY(tep->album_entry)));
    out->track_num = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tep->track_spin));
    out->genre     = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(tep->genre_combo));
    out->year      = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(tep->year_spin));
}

static void on_save_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TagEditorPane *tep = (TagEditorPane *)data;
    TrackInfo updated = {0};
    collect_editor_values(tep, &updated);
    if (tep->on_save != NULL) {
        tep->on_save(&updated, tep->user_data);
    }
    track_info_clear(&updated);
}

static void on_apply_album_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TagEditorPane *tep = (TagEditorPane *)data;
    TrackInfo updated = {0};
    collect_editor_values(tep, &updated);
    if (tep->on_apply_album != NULL) {
        tep->on_apply_album(&updated, tep->user_data);
    }
    track_info_clear(&updated);
}

static void on_autofill_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TagEditorPane *tep = (TagEditorPane *)data;
    if (tep->on_autofill != NULL) {
        tep->on_autofill(tep->user_data);
    }
}

TagEditorPane *tag_editor_pane_create(TagsSavedCb on_save,
                                      TagsSavedCb on_apply_album,
                                      TagsAutofillCb on_autofill,
                                      gpointer user_data)
{
    TagEditorPane *tep = g_new0(TagEditorPane, 1);
    tep->on_save        = on_save;
    tep->on_apply_album = on_apply_album;
    tep->on_autofill    = on_autofill;
    tep->user_data      = user_data;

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
    const gchar *genres[] = { "", "Rock", "Blues", "Pop", "Jazz", "Clásica", "Electrónica", "Folk", "Reggae" };
    for (gsize i = 0; i < G_N_ELEMENTS(genres); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tep->genre_combo), genres[i]);
    }

    gtk_widget_set_hexpand(tep->title_entry, TRUE);
    gtk_widget_set_hexpand(tep->artist_entry, TRUE);
    gtk_widget_set_hexpand(tep->album_entry, TRUE);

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

    /* Botonera derecha: Guardar pista | Aplicar a álbum | Auto-completar */
    GtkWidget *btn_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    tep->save_button        = gtk_button_new_with_label("Guardar pista");
    tep->apply_album_button = gtk_button_new_with_label("Aplicar a álbum");
    tep->autofill_button    = gtk_button_new_with_label("Auto-completar");

    gtk_widget_set_tooltip_text(tep->apply_album_button,
                                "Aplica Artista, Álbum, Género y Año a todas las pistas cargadas");
    gtk_widget_set_tooltip_text(tep->autofill_button,
                                "Detecta número de pista y título desde el nombre de cada archivo");

    g_signal_connect(tep->save_button,        "clicked", G_CALLBACK(on_save_clicked), tep);
    g_signal_connect(tep->apply_album_button, "clicked", G_CALLBACK(on_apply_album_clicked), tep);
    g_signal_connect(tep->autofill_button,    "clicked", G_CALLBACK(on_autofill_clicked), tep);

    gtk_box_pack_start(GTK_BOX(btn_vbox), tep->save_button,        FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btn_vbox), tep->apply_album_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btn_vbox), tep->autofill_button,    FALSE, FALSE, 0);

    gtk_grid_attach(GTK_GRID(grid), btn_vbox, 6, 0, 1, 2);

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
