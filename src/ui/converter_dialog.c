#include "ui/converter_dialog.h"
#include "modules/transcoder.h"

typedef struct {
    GtkWidget *dialog;
    GtkWidget *grid;
    GtkWidget *format_combo;
    GtkWidget *quality_label;
    GtkWidget *quality_combo;
    GtkWidget *rate_combo;
    GtkWidget *channels_combo;
    GtkWidget *output_chooser;
    GtkWidget *progress_bar;
    GtkWidget *status_label;
    GtkWidget *start_btn;
    GtkWidget *cancel_btn;
    const gchar *source_path;
    GPtrArray *items;
    gboolean is_full_album;
    TranscodeJob *active_job;
} ConverterDialogState;

static void populate_quality_options(ConverterDialogState *st, const gchar *fmt)
{
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(st->quality_combo));

    if (g_strcmp0(fmt, "MP3") == 0) {
        gtk_label_set_text(GTK_LABEL(st->quality_label), "Bitrate (MP3):");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "320 kbps (Máxima calidad)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "256 kbps (Alta)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "192 kbps (Estándar)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "VBR V0 (Variable alta)");
        gtk_combo_box_set_active(GTK_COMBO_BOX(st->quality_combo), 0);
        gtk_widget_set_sensitive(st->quality_combo, TRUE);
    } else if (g_strcmp0(fmt, "OGG") == 0) {
        gtk_label_set_text(GTK_LABEL(st->quality_label), "Calidad Vorbis:");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "q8 (~256 kbps)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "q6 (~192 kbps)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "q4 (~128 kbps)");
        gtk_combo_box_set_active(GTK_COMBO_BOX(st->quality_combo), 0);
        gtk_widget_set_sensitive(st->quality_combo, TRUE);
    } else if (g_strcmp0(fmt, "FLAC") == 0) {
        gtk_label_set_text(GTK_LABEL(st->quality_label), "Compresión (sin pérdida):");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "Nivel 8 (Máxima compresión)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "Nivel 5 (Equilibrado)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "Nivel 0 (Más rápido)");
        gtk_combo_box_set_active(GTK_COMBO_BOX(st->quality_combo), 1);
        gtk_widget_set_sensitive(st->quality_combo, TRUE);
    } else {
        gtk_label_set_text(GTK_LABEL(st->quality_label), "Codificación PCM:");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st->quality_combo), "PCM 16-bit sin compresión");
        gtk_combo_box_set_active(GTK_COMBO_BOX(st->quality_combo), 0);
        gtk_widget_set_sensitive(st->quality_combo, FALSE);
    }
}

static void on_format_changed(GtkComboBox *combo, gpointer data)
{
    ConverterDialogState *st = (ConverterDialogState *)data;
    gchar *fmt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(combo));
    if (fmt != NULL) {
        populate_quality_options(st, fmt);
        g_free(fmt);
    }
}

static void on_transcode_progress(gdouble fraction, const gchar *status_text, gpointer user_data)
{
    ConverterDialogState *st = (ConverterDialogState *)user_data;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->progress_bar), fraction);
    if (status_text != NULL) {
        gtk_label_set_text(GTK_LABEL(st->status_label), status_text);
    }
}

static void on_transcode_finished(gboolean success, gboolean cancelled, gint converted_count,
                                  const gchar *error_msg, gpointer user_data)
{
    ConverterDialogState *st = (ConverterDialogState *)user_data;

    transcoder_job_free(st->active_job);
    st->active_job = NULL;

    gtk_widget_set_sensitive(st->grid, TRUE);
    gtk_widget_set_sensitive(st->start_btn, TRUE);
    gtk_button_set_label(GTK_BUTTON(st->cancel_btn), "_Cerrar");

    if (cancelled) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->progress_bar), 0.0);
        gtk_label_set_text(GTK_LABEL(st->status_label), "Conversión cancelada por el usuario.");
        return;
    }

    if (success) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->progress_bar), 1.0);
        gchar *done_txt = g_strdup_printf("Completado: %d pista%s procesada%s con sus etiquetas.",
                                          converted_count,
                                          converted_count == 1 ? "" : "s",
                                          converted_count == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(st->status_label), done_txt);
        g_free(done_txt);
    } else {
        gtk_label_set_text(GTK_LABEL(st->status_label), "Error durante el proceso.");
        GtkWidget *err_dlg = gtk_message_dialog_new(
            GTK_WINDOW(st->dialog), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
            "No se pudo completar la operación:\n%s",
            error_msg ? error_msg : "Error desconocido");
        gtk_dialog_run(GTK_DIALOG(err_dlg));
        gtk_widget_destroy(err_dlg);
    }
}

static void on_start_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    ConverterDialogState *st = (ConverterDialogState *)data;
    if (st->active_job != NULL) return;

    gchar *fmt_str = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(st->format_combo));
    TranscodeFormat fmt = TRANSCODE_FMT_MP3;
    if (g_strcmp0(fmt_str, "FLAC") == 0)      fmt = TRANSCODE_FMT_FLAC;
    else if (g_strcmp0(fmt_str, "OGG") == 0)  fmt = TRANSCODE_FMT_OGG;
    else if (g_strcmp0(fmt_str, "WAV") == 0)  fmt = TRANSCODE_FMT_WAV;
    g_free(fmt_str);

    gint rate_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(st->rate_combo));
    gint sample_rate = (rate_idx == 1) ? 44100 :
                       (rate_idx == 2) ? 48000 :
                       (rate_idx == 3) ? 96000 : 0;

    gint ch_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(st->channels_combo));
    gint channels = (ch_idx == 0) ? 2 : 1;

    gchar *out_dir = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(st->output_chooser));
    if (out_dir == NULL) {
        gtk_label_set_text(GTK_LABEL(st->status_label), "Selecciona una carpeta de destino válida.");
        return;
    }

    TranscodeOptions opts = {
        .source_path   = (gchar *)st->source_path,
        .items         = st->items,
        .is_full_album = st->is_full_album,
        .format        = fmt,
        .quality_index = gtk_combo_box_get_active(GTK_COMBO_BOX(st->quality_combo)),
        .sample_rate   = sample_rate,
        .channels      = channels,
        .output_dir    = out_dir
    };

    TranscodeCallbacks cbs = {
        .on_progress = on_transcode_progress,
        .on_finished = on_transcode_finished
    };

    gtk_widget_set_sensitive(st->grid, FALSE);
    gtk_widget_set_sensitive(st->start_btn, FALSE);
    gtk_button_set_label(GTK_BUTTON(st->cancel_btn), "_Cancelar");
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(st->progress_bar), 0.0);
    gtk_label_set_text(GTK_LABEL(st->status_label), "Iniciando codificador...");

    st->active_job = transcoder_start(&opts, &cbs, st);
    g_free(out_dir);
}

static void on_cancel_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    ConverterDialogState *st = (ConverterDialogState *)data;
    if (st->active_job != NULL) {
        gtk_label_set_text(GTK_LABEL(st->status_label), "Cancelando...");
        transcoder_job_cancel(st->active_job);
    } else {
        gtk_dialog_response(GTK_DIALOG(st->dialog), GTK_RESPONSE_CLOSE);
    }
}

static gboolean on_dialog_delete_event(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    ConverterDialogState *st = (ConverterDialogState *)data;
    if (st->active_job != NULL) {
        transcoder_job_cancel(st->active_job);
        return TRUE;
    }
    return FALSE;
}

void converter_dialog_show(GtkWindow *parent, const gchar *target_title,
                           const gchar *source_path, GPtrArray *items,
                           gboolean is_full_album, const AppSettings *settings)
{
    gchar *title = g_strdup_printf("%s — HI-FI Studio",
                                   is_full_album ? "Convertir / Extraer álbum completo"
                                                 : "Convertir / Extraer pista");

    GtkWidget *dialog = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(dialog), title);
    gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 500, 360);
    g_free(title);

    ConverterDialogState st = {
        .dialog        = dialog,
        .source_path   = source_path,
        .items         = items,
        .is_full_album = is_full_album
    };

    g_signal_connect(dialog, "delete-event", G_CALLBACK(on_dialog_delete_event), &st);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content), 14);
    gtk_box_set_spacing(GTK_BOX(content), 10);

    gchar *header_markup = g_markup_printf_escaped(
        "<b>%s:</b> %s",
        is_full_album ? "Álbum seleccionado" : "Pista seleccionada",
        target_title ? target_title : "(Sin título)");
    GtkWidget *header_lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(header_lbl), header_markup);
    gtk_widget_set_halign(header_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(content), header_lbl, FALSE, FALSE, 0);
    g_free(header_markup);

    gtk_box_pack_start(GTK_BOX(content), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),
                       FALSE, FALSE, 2);

    st.grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(st.grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(st.grid), 12);

    const gchar *default_fmt = (settings && settings->default_convert_format)
                                   ? settings->default_convert_format
                                   : "MP3";
    const gchar *fmts[] = { "FLAC", "MP3", "OGG", "WAV" };
    gint active_fmt_idx = 1;

    GtkWidget *fmt_lbl = gtk_label_new("Formato de salida:");
    gtk_widget_set_halign(fmt_lbl, GTK_ALIGN_START);
    st.format_combo = gtk_combo_box_text_new();
    for (gint i = 0; i < (gint)G_N_ELEMENTS(fmts); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.format_combo), fmts[i]);
        if (g_strcmp0(default_fmt, fmts[i]) == 0) {
            active_fmt_idx = i;
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(st.format_combo), active_fmt_idx);
    gtk_widget_set_hexpand(st.format_combo, TRUE);

    st.quality_label = gtk_label_new("Calidad:");
    gtk_widget_set_halign(st.quality_label, GTK_ALIGN_START);
    st.quality_combo = gtk_combo_box_text_new();
    gtk_widget_set_hexpand(st.quality_combo, TRUE);

    GtkWidget *rate_lbl = gtk_label_new("Frecuencia de muestreo:");
    gtk_widget_set_halign(rate_lbl, GTK_ALIGN_START);
    st.rate_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.rate_combo), "Mantener original");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.rate_combo), "44100 Hz (CD Audio)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.rate_combo), "48000 Hz (Estudio)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.rate_combo), "96000 Hz (Hi-Res)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(st.rate_combo), 0);

    GtkWidget *ch_lbl = gtk_label_new("Canales:");
    gtk_widget_set_halign(ch_lbl, GTK_ALIGN_START);
    st.channels_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.channels_combo), "Estéreo (2 canales)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(st.channels_combo), "Mono (1 canal)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(st.channels_combo), 0);

    GtkWidget *out_lbl = gtk_label_new("Carpeta de destino:");
    gtk_widget_set_halign(out_lbl, GTK_ALIGN_START);
    st.output_chooser = gtk_file_chooser_button_new("Seleccionar carpeta de salida",
                                                    GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER);

    if (settings != NULL && settings->default_convert_dir != NULL &&
        *settings->default_convert_dir != '\0' &&
        g_file_test(settings->default_convert_dir, G_FILE_TEST_IS_DIR)) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(st.output_chooser),
                                            settings->default_convert_dir);
    } else if (source_path != NULL && *source_path != '\0' &&
               !g_str_has_prefix(source_path, "cdda://")) {
        gchar *dir = g_file_test(source_path, G_FILE_TEST_IS_DIR)
                         ? g_strdup(source_path)
                         : g_path_get_dirname(source_path);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(st.output_chooser), dir);
        g_free(dir);
    } else if (settings != NULL && settings->default_music_dir != NULL &&
               g_file_test(settings->default_music_dir, G_FILE_TEST_IS_DIR)) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(st.output_chooser),
                                            settings->default_music_dir);
    }

    gtk_grid_attach(GTK_GRID(st.grid), fmt_lbl,           0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.format_combo,   1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.quality_label,  0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.quality_combo,  1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), rate_lbl,          0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.rate_combo,     1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), ch_lbl,            0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.channels_combo, 1, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), out_lbl,           0, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(st.grid), st.output_chooser, 1, 4, 1, 1);

    gtk_box_pack_start(GTK_BOX(content), st.grid, TRUE, TRUE, 4);

    st.progress_bar = gtk_progress_bar_new();
    st.status_label = gtk_label_new("Listo para iniciar.");
    gtk_widget_set_halign(st.status_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(st.status_label), PANGO_ELLIPSIZE_END);

    gtk_box_pack_start(GTK_BOX(content), st.progress_bar, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(content), st.status_label, FALSE, FALSE, 0);

    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    st.cancel_btn = gtk_button_new_with_mnemonic("_Cerrar");
    st.start_btn  = gtk_button_new_with_mnemonic("_Iniciar");
    gtk_style_context_add_class(gtk_widget_get_style_context(st.start_btn), "suggested-action");

    g_signal_connect(st.cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), &st);
    g_signal_connect(st.start_btn,  "clicked", G_CALLBACK(on_start_clicked), &st);

    gtk_box_pack_start(GTK_BOX(btn_box), st.cancel_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(btn_box), st.start_btn,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), btn_box, FALSE, FALSE, 4);

    populate_quality_options(&st, fmts[active_fmt_idx]);
    g_signal_connect(st.format_combo, "changed", G_CALLBACK(on_format_changed), &st);

    gtk_widget_show_all(dialog);
    gtk_dialog_run(GTK_DIALOG(dialog));

    if (st.active_job != NULL) {
        transcoder_job_cancel(st.active_job);
        transcoder_job_free(st.active_job);
    }

    gtk_widget_destroy(dialog);
}
