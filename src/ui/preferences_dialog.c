#include "ui/preferences_dialog.h"

static void on_clear_out_dir_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(data);
    gtk_file_chooser_unselect_all(chooser);
}

gboolean preferences_dialog_show(GtkWindow *parent, AppSettings *settings)
{
    if (settings == NULL) return FALSE;

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Preferencias — HI-FI Studio",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar preferencias", GTK_RESPONSE_ACCEPT,
        NULL);

    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 520, 290);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content), 14);
    gtk_box_set_spacing(GTK_BOX(content), 12);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);

    /* 1. Carpeta inicial de música */
    GtkWidget *music_lbl = gtk_label_new("Carpeta de música al iniciar:");
    gtk_widget_set_halign(music_lbl, GTK_ALIGN_START);
    GtkWidget *music_chooser = gtk_file_chooser_button_new(
        "Seleccionar carpeta de música inicial", GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER);
    gtk_widget_set_hexpand(music_chooser, TRUE);
    if (settings->default_music_dir != NULL && *settings->default_music_dir != '\0') {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(music_chooser),
                                            settings->default_music_dir);
    }

    /* 2. Reproducción sin pausas (Gapless) */
    GtkWidget *gap_lbl = gtk_label_new("Reproducción sin pausas (Gapless):");
    gtk_widget_set_halign(gap_lbl, GTK_ALIGN_START);
    GtkWidget *gap_switch = gtk_switch_new();
    gtk_widget_set_halign(gap_switch, GTK_ALIGN_START);
    gtk_switch_set_active(GTK_SWITCH(gap_switch), settings->gapless_enabled);

    /* 3. Formato de conversión predeterminado */
    GtkWidget *fmt_lbl = gtk_label_new("Formato de conversión por defecto:");
    gtk_widget_set_halign(fmt_lbl, GTK_ALIGN_START);
    GtkWidget *fmt_combo = gtk_combo_box_text_new();
    const gchar *fmts[] = { "FLAC", "MP3", "OGG", "WAV" };
    gint active_fmt = 1;
    for (gint i = 0; i < (gint)G_N_ELEMENTS(fmts); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(fmt_combo), fmts[i]);
        if (g_strcmp0(settings->default_convert_format, fmts[i]) == 0) {
            active_fmt = i;
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(fmt_combo), active_fmt);

    /* 4. Carpeta de salida predeterminada para conversiones */
    GtkWidget *out_lbl = gtk_label_new("Carpeta destino por defecto:");
    gtk_widget_set_halign(out_lbl, GTK_ALIGN_START);

    GtkWidget *out_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *out_chooser = gtk_file_chooser_button_new(
        "Usar carpeta del álbum (por defecto)", GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER);
    gtk_widget_set_hexpand(out_chooser, TRUE);
    if (settings->default_convert_dir != NULL && *settings->default_convert_dir != '\0') {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(out_chooser),
                                            settings->default_convert_dir);
    }
    GtkWidget *clear_btn = gtk_button_new_with_label("Usar carpeta del álbum");
    g_signal_connect(clear_btn, "clicked", G_CALLBACK(on_clear_out_dir_clicked), out_chooser);
    gtk_box_pack_start(GTK_BOX(out_box), out_chooser, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(out_box), clear_btn,   FALSE, FALSE, 0);

    gtk_grid_attach(GTK_GRID(grid), music_lbl,     0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), music_chooser, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gap_lbl,       0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gap_switch,    1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), fmt_lbl,       0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), fmt_combo,     1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), out_lbl,       0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), out_box,       1, 3, 1, 1);

    gtk_box_pack_start(GTK_BOX(content), grid, TRUE, TRUE, 0);
    gtk_widget_show_all(dialog);

    gboolean saved = FALSE;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *new_music = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(music_chooser));
        if (new_music != NULL) {
            g_free(settings->default_music_dir);
            settings->default_music_dir = new_music;
        }

        settings->gapless_enabled = gtk_switch_get_active(GTK_SWITCH(gap_switch));

        gchar *new_fmt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(fmt_combo));
        if (new_fmt != NULL) {
            g_free(settings->default_convert_format);
            settings->default_convert_format = new_fmt;
        }

        gchar *new_out = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(out_chooser));
        g_free(settings->default_convert_dir);
        settings->default_convert_dir = new_out ? new_out : g_strdup("");

        app_settings_save(settings);
        saved = TRUE;
    }

    gtk_widget_destroy(dialog);
    return saved;
}
