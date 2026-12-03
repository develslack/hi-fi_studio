#include "ui/track_list.h"
#include <string.h>

typedef struct {
    TrackList *tl;
    GtkWidget *row;
    TrackInfo *info;
    GtkWidget *num_label;
    GtkWidget *title_label;
    GtkWidget *artist_label;
    GtkWidget *format_label;
} TrackRowData;

void track_info_clear(TrackInfo *info)
{
    if (info == NULL) return;
    g_free(info->title);
    g_free(info->artist);
    g_free(info->album);
    g_free(info->format);
    g_free(info->genre);
    g_free(info->duration);
    g_free(info->file_path);
}

void track_info_free(TrackInfo *info)
{
    if (info != NULL) {
        track_info_clear(info);
        g_free(info);
    }
}

TrackInfo *track_info_copy(const TrackInfo *src)
{
    if (src == NULL) return NULL;
    TrackInfo *dst = g_new0(TrackInfo, 1);
    dst->title     = g_strdup(src->title ? src->title : "");
    dst->artist    = g_strdup(src->artist ? src->artist : "");
    dst->album     = g_strdup(src->album ? src->album : "");
    dst->format    = g_strdup(src->format ? src->format : "");
    dst->track_num = src->track_num;
    dst->genre     = g_strdup(src->genre ? src->genre : "");
    dst->year      = src->year;
    dst->duration  = g_strdup(src->duration ? src->duration : "0:00");
    dst->file_path = g_strdup(src->file_path ? src->file_path : "");
    return dst;
}

static void track_row_data_free(gpointer data)
{
    TrackRowData *rd = (TrackRowData *)data;
    if (rd != NULL) {
        track_info_free(rd->info);
        g_free(rd);
    }
}

static gboolean is_convertible_format(const gchar *fmt)
{
    if (fmt == NULL) return FALSE;
    const gchar *supported[] = {
        "MP3", "OGG", "FLAC", "WAV", "M4A", "OPUS", "AAC", "WMA", "APE", "CDDA"
    };
    for (gsize i = 0; i < G_N_ELEMENTS(supported); i++) {
        if (g_ascii_strcasecmp(fmt, supported[i]) == 0) return TRUE;
    }
    return FALSE;
}

static void format_time(gdouble seconds, gchar *buf, gsize buf_size)
{
    if (seconds < 0.0) seconds = 0.0;
    gint total = (gint)seconds;
    gint mins = total / 60;
    gint secs = total % 60;
    g_snprintf(buf, buf_size, "%02d:%02d", mins, secs);
}

static gchar *find_welcome_logo_path(void)
{
    gchar *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe != NULL) {
        gchar *bin_dir = g_path_get_dirname(exe);
        gchar *installed = g_build_filename(bin_dir, "..", "icons", "hifiStudio.svg", NULL);
        g_free(bin_dir);
        g_free(exe);
        if (g_file_test(installed, G_FILE_TEST_IS_REGULAR)) {
            return installed;
        }
        g_free(installed);
    }

    if (g_file_test("resources/icons/hifiStudio.svg", G_FILE_TEST_IS_REGULAR)) {
        return g_strdup("resources/icons/hifiStudio.svg");
    }
    return NULL;
}

static void on_tab_toggled(GtkToggleButton *btn, gpointer data)
{
    TrackList *tl = (TrackList *)data;
    if (tl->suppress_signals || !gtk_toggle_button_get_active(btn)) return;

    TrackViewMode mode = (TrackViewMode)GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(btn), "view-mode"));
    track_list_set_view_mode(tl, mode);
    if (tl->callbacks.on_view_mode_changed != NULL) {
        tl->callbacks.on_view_mode_changed(mode, tl->user_data);
    }
}

static void on_playlist_combo_changed(GtkComboBox *combo, gpointer data)
{
    TrackList *tl = (TrackList *)data;
    if (tl->suppress_signals) return;

    gchar *name = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(combo));
    if (name != NULL && tl->callbacks.on_playlist_selected != NULL) {
        tl->callbacks.on_playlist_selected(name, tl->user_data);
    }
    g_free(name);
}

static void on_new_pl_btn_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    if (tl->callbacks.on_new_playlist_clicked != NULL) {
        tl->callbacks.on_new_playlist_clicked(tl->user_data);
    }
}

static void on_del_pl_btn_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    gchar *name = track_list_get_selected_playlist(tl);
    if (name != NULL && tl->callbacks.on_delete_playlist_clicked != NULL) {
        tl->callbacks.on_delete_playlist_clicked(name, tl->user_data);
    }
    g_free(name);
}

static void on_aux_clear_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    if (tl->callbacks.on_clear_active_list != NULL) {
        tl->callbacks.on_clear_active_list(tl->user_data);
    }
}

static void on_btn_prev(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_prev)  tl->callbacks.on_prev(tl->user_data); }
static void on_btn_play(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_play)  tl->callbacks.on_play(tl->user_data); }
static void on_btn_pause(GtkButton *b, gpointer d) { (void)b; TrackList *tl = d; if (tl->callbacks.on_pause) tl->callbacks.on_pause(tl->user_data); }
static void on_btn_stop(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_stop)  tl->callbacks.on_stop(tl->user_data); }
static void on_btn_next(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_next)  tl->callbacks.on_next(tl->user_data); }

static void on_shuffle_toggled(GtkToggleButton *btn, gpointer data)
{
    TrackList *tl = (TrackList *)data;
    if (tl->callbacks.on_shuffle_toggled != NULL) {
        tl->callbacks.on_shuffle_toggled(gtk_toggle_button_get_active(btn), tl->user_data);
    }
}

static void update_repeat_button_ui(TrackList *tl)
{
    switch (tl->repeat_mode) {
        case REPEAT_MODE_ALBUM:
            gtk_button_set_label(GTK_BUTTON(tl->repeat_btn), "Repetir: Álbum");
            gtk_widget_set_tooltip_text(tl->repeat_btn, "Repetir todo el álbum/lista");
            break;
        case REPEAT_MODE_TRACK:
            gtk_button_set_label(GTK_BUTTON(tl->repeat_btn), "Repetir: Pista");
            gtk_widget_set_tooltip_text(tl->repeat_btn, "Repetir continuamente la pista actual");
            break;
        default:
            gtk_button_set_label(GTK_BUTTON(tl->repeat_btn), "Repetir: No");
            gtk_widget_set_tooltip_text(tl->repeat_btn, "Repetición desactivada");
            break;
    }
}

static void on_repeat_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    tl->repeat_mode = (RepeatMode)((tl->repeat_mode + 1) % REPEAT_MODE_COUNT);
    update_repeat_button_ui(tl);
    if (tl->callbacks.on_repeat_changed != NULL) {
        tl->callbacks.on_repeat_changed(tl->repeat_mode, tl->user_data);
    }
}

static void on_btn_convert_album(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    if (tl->callbacks.on_convert_album) {
        tl->callbacks.on_convert_album(tl->current_album_name, tl->current_album_dir, tl->user_data);
    }
}

static gboolean on_progress_change_value(GtkRange *range, GtkScrollType scroll,
                                         gdouble value, gpointer data)
{
    (void)scroll;
    TrackList *tl = (TrackList *)data;
    GtkAdjustment *adj = gtk_range_get_adjustment(range);
    gdouble upper = gtk_adjustment_get_upper(adj);

    if (value < 0.0) value = 0.0;
    if (value > upper) value = upper;

    if (tl->callbacks.on_seek != NULL) {
        tl->callbacks.on_seek(value, tl->user_data);
    }
    return FALSE;
}

static void on_volume_value_changed(GtkScaleButton *btn, gdouble value, gpointer data)
{
    (void)btn;
    TrackList *tl = (TrackList *)data;
    if (tl->callbacks.on_volume_changed != NULL) {
        tl->callbacks.on_volume_changed(value, tl->user_data);
    }
}

static void on_row_convert_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackRowData *rd = (TrackRowData *)data;
    if (rd->tl->callbacks.on_convert_track) {
        rd->tl->callbacks.on_convert_track(rd->info, rd->tl->user_data);
    }
}

static void on_row_share_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackRowData *rd = (TrackRowData *)data;
    if (rd->tl->callbacks.on_share_track) {
        rd->tl->callbacks.on_share_track(rd->info, rd->tl->user_data);
    }
}

static void on_row_enqueue_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackRowData *rd = (TrackRowData *)data;
    if (rd->tl->callbacks.on_enqueue_track) {
        rd->tl->callbacks.on_enqueue_track(rd->info, rd->tl->user_data);
    }
}

static void on_row_list_action_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackRowData *rd = (TrackRowData *)data;
    if (rd->tl->view_mode == TRACK_VIEW_PLAYLISTS || rd->tl->view_mode == TRACK_VIEW_QUEUE) {
        if (rd->tl->callbacks.on_remove_row != NULL) {
            gint idx = gtk_list_box_row_get_index(GTK_LIST_BOX_ROW(rd->row));
            rd->tl->callbacks.on_remove_row(idx, rd->info, rd->tl->user_data);
        }
    } else if (rd->tl->callbacks.on_add_to_playlist != NULL) {
        rd->tl->callbacks.on_add_to_playlist(rd->info, rd->tl->user_data);
    }
}

static void on_list_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    (void)box;
    if (row == NULL) return;
    TrackList *tl = (TrackList *)data;
    TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
    if (rd != NULL && tl->callbacks.on_selected) {
        tl->callbacks.on_selected(rd->info, tl->user_data);
    }
}

static void on_list_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    (void)box;
    if (row == NULL) return;
    TrackList *tl = (TrackList *)data;
    TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
    if (rd != NULL && tl->callbacks.on_activated) {
        tl->callbacks.on_activated(rd->info, tl->user_data);
    }
}

static gboolean track_filter_func(GtkListBoxRow *row, gpointer data)
{
    TrackList *tl = (TrackList *)data;
    const gchar *query = gtk_entry_get_text(GTK_ENTRY(tl->search_entry));
    if (query == NULL || *query == '\0') return TRUE;

    TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
    if (rd == NULL || rd->info == NULL) return TRUE;

    gchar *q = g_utf8_strdown(query, -1);
    gboolean match = FALSE;
    const gchar *fields[] = { rd->info->title, rd->info->artist, rd->info->album, rd->info->genre };
    for (gsize i = 0; i < G_N_ELEMENTS(fields); i++) {
        if (fields[i] != NULL) {
            gchar *f = g_utf8_strdown(fields[i], -1);
            if (strstr(f, q) != NULL) match = TRUE;
            g_free(f);
        }
        if (match) break;
    }
    g_free(q);
    return match;
}

static void on_search_changed(GtkSearchEntry *entry, gpointer data)
{
    (void)entry;
    TrackList *tl = (TrackList *)data;
    gtk_list_box_invalidate_filter(GTK_LIST_BOX(tl->list_box));
}

static GtkWidget *create_big_transport_btn(const gchar *icon_name, const gchar *tooltip,
                                           gint icon_px, GCallback cb, gpointer data)
{
    GtkWidget *btn = gtk_button_new();
    GtkWidget *img = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(img), icon_px);
    gtk_button_set_image(GTK_BUTTON(btn), img);
    gtk_widget_set_tooltip_text(btn, tooltip);
    gtk_widget_set_size_request(btn, icon_px + 20, icon_px + 14);
    if (cb != NULL) g_signal_connect(btn, "clicked", cb, data);
    return btn;
}

static GtkWidget *build_welcome_page(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);

    GtkWidget *logo = NULL;
    gchar *svg_path = find_welcome_logo_path();
    if (svg_path != NULL) {
        GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(svg_path, 128, 128, TRUE, NULL);
        if (pix != NULL) {
            logo = gtk_image_new_from_pixbuf(pix);
            g_object_unref(pix);
        }
        g_free(svg_path);
    }
    if (logo == NULL) {
        logo = gtk_image_new_from_icon_name("multimedia-audio-player", GTK_ICON_SIZE_DIALOG);
        gtk_image_set_pixel_size(GTK_IMAGE(logo), 128);
    }

    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title),
                         "<span size='xx-large' weight='bold'>HI-FI Studio</span>");

    GtkWidget *subtitle = gtk_label_new(
        "Reproductor • Extractor / Conversor (MP3, OGG, FLAC, WAV) • Editor de Etiquetas\n\n"
        "Navega en el panel izquierdo o arrastra una carpeta / archivos de audio aquí.");
    gtk_label_set_justify(GTK_LABEL(subtitle), GTK_JUSTIFY_CENTER);

    gtk_box_pack_start(GTK_BOX(box), logo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), subtitle, FALSE, FALSE, 0);

    return box;
}

static GtkWidget *create_mode_tab(GtkRadioButton *group, const gchar *label,
                                  TrackViewMode mode, TrackList *tl)
{
    GtkWidget *btn = gtk_radio_button_new_with_label_from_widget(group, label);
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(btn), FALSE);
    g_object_set_data(G_OBJECT(btn), "view-mode", GINT_TO_POINTER(mode));
    g_signal_connect(btn, "toggled", G_CALLBACK(on_tab_toggled), tl);
    return btn;
}

TrackList *track_list_create(const TrackListCallbacks *callbacks, gpointer user_data)
{
    TrackList *tl = g_new0(TrackList, 1);
    if (callbacks != NULL) tl->callbacks = *callbacks;
    tl->user_data = user_data;

    tl->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(tl->container, 6);
    gtk_widget_set_margin_start(tl->container, 6);
    gtk_widget_set_margin_end(tl->container, 6);

    GtkWidget *nav_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(nav_box, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(nav_box), "linked");

    tl->tab_collection = create_mode_tab(NULL, "Lista de colecciones", TRACK_VIEW_COLLECTION, tl);
    tl->tab_playlists  = create_mode_tab(GTK_RADIO_BUTTON(tl->tab_collection), "Listas de reproducción", TRACK_VIEW_PLAYLISTS, tl);
    tl->tab_queue      = create_mode_tab(GTK_RADIO_BUTTON(tl->tab_collection), "Cola de reproducción", TRACK_VIEW_QUEUE, tl);
    tl->tab_history    = create_mode_tab(GTK_RADIO_BUTTON(tl->tab_collection), "Historial", TRACK_VIEW_HISTORY, tl);

    gtk_box_pack_start(GTK_BOX(nav_box), tl->tab_collection, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav_box), tl->tab_playlists,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav_box), tl->tab_queue,      FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav_box), tl->tab_history,    FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), nav_box, FALSE, FALSE, 0);

    tl->playlist_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(tl->playlist_bar, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(tl->playlist_bar, TRUE);

    GtkWidget *pl_lbl = gtk_label_new("Lista activa:");
    tl->playlist_combo = gtk_combo_box_text_new();
    gtk_widget_set_size_request(tl->playlist_combo, 240, -1);
    g_signal_connect(tl->playlist_combo, "changed", G_CALLBACK(on_playlist_combo_changed), tl);

    GtkWidget *new_pl_btn = gtk_button_new_with_label("Nueva lista");
    g_signal_connect(new_pl_btn, "clicked", G_CALLBACK(on_new_pl_btn_clicked), tl);

    tl->del_playlist_btn = gtk_button_new_with_label("Eliminar lista");
    g_signal_connect(tl->del_playlist_btn, "clicked", G_CALLBACK(on_del_pl_btn_clicked), tl);

    gtk_box_pack_start(GTK_BOX(tl->playlist_bar), pl_lbl,               FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->playlist_bar), tl->playlist_combo,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->playlist_bar), new_pl_btn,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->playlist_bar), tl->del_playlist_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), tl->playlist_bar, FALSE, FALSE, 2);

    tl->aux_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(tl->aux_bar, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(tl->aux_bar, TRUE);

    tl->aux_info_label = gtk_label_new("");
    tl->aux_clear_btn = gtk_button_new_with_label("Vaciar");
    g_signal_connect(tl->aux_clear_btn, "clicked", G_CALLBACK(on_aux_clear_clicked), tl);

    gtk_box_pack_start(GTK_BOX(tl->aux_bar), tl->aux_info_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->aux_bar), tl->aux_clear_btn,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), tl->aux_bar, FALSE, FALSE, 2);

    tl->playback_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(tl->playback_revealer),
                                     GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(tl->playback_revealer), FALSE);

    GtkWidget *pb_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(pb_vbox, 4);
    gtk_widget_set_margin_bottom(pb_vbox, 4);

    GtkWidget *transport_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(transport_row, GTK_ALIGN_CENTER);

    tl->shuffle_btn = gtk_toggle_button_new();
    gtk_button_set_image(GTK_BUTTON(tl->shuffle_btn),
                         gtk_image_new_from_icon_name("media-playlist-shuffle", GTK_ICON_SIZE_BUTTON));
    gtk_widget_set_tooltip_text(tl->shuffle_btn, "Reproducción aleatoria (Shuffle)");
    g_signal_connect(tl->shuffle_btn, "toggled", G_CALLBACK(on_shuffle_toggled), tl);

    tl->repeat_btn = gtk_button_new_with_label("Repetir: No");
    gtk_button_set_image(GTK_BUTTON(tl->repeat_btn),
                         gtk_image_new_from_icon_name("media-playlist-repeat", GTK_ICON_SIZE_BUTTON));
    gtk_button_set_always_show_image(GTK_BUTTON(tl->repeat_btn), TRUE);
    g_signal_connect(tl->repeat_btn, "clicked", G_CALLBACK(on_repeat_clicked), tl);

    gtk_box_pack_start(GTK_BOX(transport_row), tl->shuffle_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row),
        create_big_transport_btn("media-skip-backward", "Anterior", 28, G_CALLBACK(on_btn_prev), tl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row),
        create_big_transport_btn("media-playback-start", "Reproducir", 38, G_CALLBACK(on_btn_play), tl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row),
        create_big_transport_btn("media-playback-pause", "Pausar", 32, G_CALLBACK(on_btn_pause), tl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row),
        create_big_transport_btn("media-playback-stop", "Detener", 28, G_CALLBACK(on_btn_stop), tl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row),
        create_big_transport_btn("media-skip-forward", "Siguiente", 28, G_CALLBACK(on_btn_next), tl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(transport_row), tl->repeat_btn, FALSE, FALSE, 0);

    tl->convert_album_btn = gtk_button_new_with_label("Convertir todo el álbum");
    gtk_button_set_image(GTK_BUTTON(tl->convert_album_btn),
                         gtk_image_new_from_icon_name("audio-x-generic", GTK_ICON_SIZE_BUTTON));
    gtk_button_set_always_show_image(GTK_BUTTON(tl->convert_album_btn), TRUE);
    gtk_widget_set_sensitive(tl->convert_album_btn, FALSE);
    gtk_widget_set_margin_start(tl->convert_album_btn, 10);
    g_signal_connect(tl->convert_album_btn, "clicked", G_CALLBACK(on_btn_convert_album), tl);
    gtk_box_pack_start(GTK_BOX(transport_row), tl->convert_album_btn, FALSE, FALSE, 0);

    GtkWidget *slider_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    tl->pos_label = gtk_label_new("00:00");
    tl->dur_label = gtk_label_new("00:00");
    gtk_widget_set_size_request(tl->pos_label, 42, -1);
    gtk_widget_set_size_request(tl->dur_label, 42, -1);

    tl->progress_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 1.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(tl->progress_scale), FALSE);
    g_signal_connect(tl->progress_scale, "change-value", G_CALLBACK(on_progress_change_value), tl);

    tl->volume_button = gtk_volume_button_new();
    gtk_scale_button_set_value(GTK_SCALE_BUTTON(tl->volume_button), 0.8);
    g_signal_connect(tl->volume_button, "value-changed", G_CALLBACK(on_volume_value_changed), tl);

    gtk_box_pack_start(GTK_BOX(slider_row), tl->pos_label,      FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(slider_row), tl->progress_scale, TRUE,  TRUE,  2);
    gtk_box_pack_start(GTK_BOX(slider_row), tl->dur_label,      FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(slider_row), tl->volume_button,  FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(pb_vbox), transport_row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pb_vbox), slider_row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pb_vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(tl->playback_revealer), pb_vbox);
    gtk_box_pack_start(GTK_BOX(tl->container), tl->playback_revealer, FALSE, FALSE, 0);

    tl->search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    tl->search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(tl->search_entry), "Búsqueda...");
    g_signal_connect(tl->search_entry, "search-changed", G_CALLBACK(on_search_changed), tl);
    gtk_box_pack_start(GTK_BOX(tl->search_box), tl->search_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), tl->search_box, FALSE, FALSE, 0);

    tl->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(tl->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(tl->stack), build_welcome_page(), "welcome");

    GtkWidget *tracks_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(header, 8);
    gtk_widget_set_margin_end(header, 8);

    GtkWidget *h_num = gtk_label_new("#");
    GtkWidget *h_tit = gtk_label_new("Nombre de la pista");
    GtkWidget *h_art = gtk_label_new("Artista");
    GtkWidget *h_fmt = gtk_label_new("Formato");
    GtkWidget *h_act = gtk_label_new("Acciones");
    gtk_widget_set_size_request(h_num, 30, -1);
    gtk_widget_set_halign(h_tit, GTK_ALIGN_START);
    gtk_widget_set_size_request(h_art, 130, -1);
    gtk_widget_set_halign(h_art, GTK_ALIGN_START);
    gtk_widget_set_size_request(h_fmt, 60, -1);
    gtk_widget_set_size_request(h_act, 305, -1);

    gtk_box_pack_start(GTK_BOX(header), h_num, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), h_tit, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(header), h_art, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), h_fmt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(header), h_act, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(tracks_page), header, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(tracks_page), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);

    tl->list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(tl->list_box), GTK_SELECTION_SINGLE);
    gtk_list_box_set_filter_func(GTK_LIST_BOX(tl->list_box), track_filter_func, tl, NULL);
    g_signal_connect(tl->list_box, "row-selected", G_CALLBACK(on_list_row_selected), tl);
    g_signal_connect(tl->list_box, "row-activated", G_CALLBACK(on_list_row_activated), tl);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroll), tl->list_box);
    gtk_box_pack_start(GTK_BOX(tracks_page), scroll, TRUE, TRUE, 0);

    gtk_stack_add_named(GTK_STACK(tl->stack), tracks_page, "tracks");
    gtk_stack_set_visible_child_name(GTK_STACK(tl->stack), "welcome");

    gtk_box_pack_start(GTK_BOX(tl->container), tl->stack, TRUE, TRUE, 0);
    return tl;
}

void track_list_set_search_visible(TrackList *tl, gboolean visible)
{
    if (tl != NULL && tl->search_box != NULL) {
        gtk_widget_set_visible(tl->search_box, visible);
    }
}

void track_list_set_view_mode(TrackList *tl, TrackViewMode mode)
{
    if (tl == NULL) return;
    tl->view_mode = mode;

    tl->suppress_signals = TRUE;
    GtkWidget *target_tab = (mode == TRACK_VIEW_PLAYLISTS) ? tl->tab_playlists :
                            (mode == TRACK_VIEW_QUEUE)     ? tl->tab_queue :
                            (mode == TRACK_VIEW_HISTORY)   ? tl->tab_history :
                                                             tl->tab_collection;
    if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(target_tab))) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(target_tab), TRUE);
    }
    tl->suppress_signals = FALSE;

    gtk_widget_hide(tl->playlist_bar);
    gtk_widget_hide(tl->aux_bar);

    if (mode == TRACK_VIEW_PLAYLISTS) {
        gtk_widget_set_no_show_all(tl->playlist_bar, FALSE);
        gtk_widget_show_all(tl->playlist_bar);
        gtk_widget_hide(tl->convert_album_btn);
    } else if (mode == TRACK_VIEW_QUEUE || mode == TRACK_VIEW_HISTORY) {
        gtk_button_set_label(GTK_BUTTON(tl->aux_clear_btn),
                             (mode == TRACK_VIEW_QUEUE) ? "Vaciar cola" : "Limpiar historial");
        gtk_widget_set_no_show_all(tl->aux_bar, FALSE);
        gtk_widget_show_all(tl->aux_bar);
        gtk_widget_hide(tl->convert_album_btn);
    } else {
        gtk_widget_show(tl->convert_album_btn);
    }
}

void track_list_set_aux_status(TrackList *tl, const gchar *info_text, gboolean can_clear)
{
    if (tl == NULL) return;
    gtk_label_set_text(GTK_LABEL(tl->aux_info_label), info_text ? info_text : "");
    gtk_widget_set_sensitive(tl->aux_clear_btn, can_clear);
}

void track_list_set_playlists(TrackList *tl, GPtrArray *names, const gchar *select_name)
{
    if (tl == NULL) return;

    tl->suppress_signals = TRUE;
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(tl->playlist_combo));

    gint active_idx = 0;
    if (names != NULL) {
        for (guint i = 0; i < names->len; i++) {
            const gchar *n = (const gchar *)g_ptr_array_index(names, i);
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(tl->playlist_combo), n);
            if (select_name != NULL && g_strcmp0(n, select_name) == 0) {
                active_idx = (gint)i;
            }
        }
    }

    gboolean has_items = (names != NULL && names->len > 0);
    gtk_widget_set_sensitive(tl->playlist_combo, has_items);
    gtk_widget_set_sensitive(tl->del_playlist_btn, has_items);

    if (has_items) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(tl->playlist_combo), active_idx);
    }

    tl->suppress_signals = FALSE;
}

gchar *track_list_get_selected_playlist(TrackList *tl)
{
    if (tl == NULL) return NULL;
    return gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(tl->playlist_combo));
}

void track_list_clear(TrackList *tl)
{
    if (tl == NULL) return;
    GList *children = gtk_container_get_children(GTK_CONTAINER(tl->list_box));
    for (GList *l = children; l != NULL; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
    tl->has_convertible_tracks = FALSE;
    gtk_widget_set_sensitive(tl->convert_album_btn, FALSE);
}

void track_list_show_welcome(TrackList *tl)
{
    if (tl == NULL) return;
    track_list_clear(tl);
    track_list_set_progress(tl, 0.0, 0.0);
    gtk_revealer_set_reveal_child(GTK_REVEALER(tl->playback_revealer), FALSE);
    gtk_stack_set_visible_child_name(GTK_STACK(tl->stack), "welcome");
}

void track_list_begin_album(TrackList *tl, const gchar *album_name, const gchar *album_dir)
{
    if (tl == NULL) return;
    track_list_clear(tl);
    g_free(tl->current_album_name);
    g_free(tl->current_album_dir);
    tl->current_album_name = g_strdup(album_name ? album_name : "Álbum");
    tl->current_album_dir  = g_strdup(album_dir ? album_dir : "");
}

void track_list_add_track(TrackList *tl, const TrackInfo *info)
{
    if (tl == NULL || info == NULL) return;

    TrackRowData *rd = g_new0(TrackRowData, 1);
    rd->tl = tl;
    rd->info = track_info_copy(info);

    GtkWidget *row = gtk_list_box_row_new();
    rd->row = row;
    g_object_set_data_full(G_OBJECT(row), "track-row-data", rd, track_row_data_free);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(hbox, 6);
    gtk_widget_set_margin_end(hbox, 6);
    gtk_widget_set_margin_top(hbox, 3);
    gtk_widget_set_margin_bottom(hbox, 3);

    gchar num_buf[16];
    g_snprintf(num_buf, sizeof(num_buf), "%d", info->track_num);
    rd->num_label = gtk_label_new(info->track_num > 0 ? num_buf : "-");
    gtk_widget_set_size_request(rd->num_label, 30, -1);

    rd->title_label = gtk_label_new(rd->info->title);
    gtk_widget_set_halign(rd->title_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(rd->title_label), PANGO_ELLIPSIZE_END);

    rd->artist_label = gtk_label_new(rd->info->artist);
    gtk_widget_set_size_request(rd->artist_label, 130, -1);
    gtk_widget_set_halign(rd->artist_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(rd->artist_label), PANGO_ELLIPSIZE_END);

    rd->format_label = gtk_label_new(rd->info->format);
    gtk_widget_set_size_request(rd->format_label, 60, -1);

    GtkWidget *actions_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *btn_conv  = gtk_button_new_with_label("Convertir");
    GtkWidget *btn_share = gtk_button_new_with_label("Compartir");

    g_signal_connect(btn_conv,  "clicked", G_CALLBACK(on_row_convert_clicked), rd);
    g_signal_connect(btn_share, "clicked", G_CALLBACK(on_row_share_clicked), rd);

    gtk_box_pack_start(GTK_BOX(actions_box), btn_conv,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions_box), btn_share, FALSE, FALSE, 0);

    if (tl->view_mode != TRACK_VIEW_QUEUE) {
        GtkWidget *btn_q = gtk_button_new_with_label("+ Cola");
        gtk_widget_set_tooltip_text(btn_q, "Encolar pista en Cola de reproducción");
        g_signal_connect(btn_q, "clicked", G_CALLBACK(on_row_enqueue_clicked), rd);
        gtk_box_pack_start(GTK_BOX(actions_box), btn_q, FALSE, FALSE, 0);
    }

    const gchar *list_btn_label =
        (tl->view_mode == TRACK_VIEW_PLAYLISTS) ? "Quitar de lista" :
        (tl->view_mode == TRACK_VIEW_QUEUE)     ? "Quitar de cola" :
                                                  "Añadir a lista";
    GtkWidget *btn_list = gtk_button_new_with_label(list_btn_label);
    g_signal_connect(btn_list, "clicked", G_CALLBACK(on_row_list_action_clicked), rd);
    gtk_box_pack_start(GTK_BOX(actions_box), btn_list, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(hbox), rd->num_label,    FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), rd->title_label,  TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(hbox), rd->artist_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), rd->format_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), actions_box,      FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(row), hbox);
    gtk_container_add(GTK_CONTAINER(tl->list_box), row);
    gtk_widget_show_all(row);

    gtk_stack_set_visible_child_name(GTK_STACK(tl->stack), "tracks");
    gtk_revealer_set_reveal_child(GTK_REVEALER(tl->playback_revealer), TRUE);

    if (is_convertible_format(rd->info->format)) {
        tl->has_convertible_tracks = TRUE;
        gtk_widget_set_sensitive(tl->convert_album_btn, TRUE);
    }
}

void track_list_update_selected(TrackList *tl, const TrackInfo *info)
{
    if (tl == NULL || info == NULL) return;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(tl->list_box));
    if (row == NULL) return;

    TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
    if (rd == NULL) return;

    g_free(rd->info->title);  rd->info->title  = g_strdup(info->title ? info->title : "");
    g_free(rd->info->artist); rd->info->artist = g_strdup(info->artist ? info->artist : "");
    g_free(rd->info->album);  rd->info->album  = g_strdup(info->album ? info->album : "");
    g_free(rd->info->genre);  rd->info->genre  = g_strdup(info->genre ? info->genre : "");
    rd->info->track_num = info->track_num;
    rd->info->year      = info->year;

    gchar num_buf[16];
    g_snprintf(num_buf, sizeof(num_buf), "%d", rd->info->track_num);
    gtk_label_set_text(GTK_LABEL(rd->num_label), rd->info->track_num > 0 ? num_buf : "-");
    gtk_label_set_text(GTK_LABEL(rd->title_label), rd->info->title);
    gtk_label_set_text(GTK_LABEL(rd->artist_label), rd->info->artist);
}

GPtrArray *track_list_get_all_tracks(TrackList *tl)
{
    GPtrArray *arr = g_ptr_array_new_with_free_func((GDestroyNotify)track_info_free);
    if (tl == NULL) return arr;

    GList *children = gtk_container_get_children(GTK_CONTAINER(tl->list_box));
    for (GList *l = children; l != NULL; l = l->next) {
        TrackRowData *rd = g_object_get_data(G_OBJECT(l->data), "track-row-data");
        if (rd != NULL && rd->info != NULL) {
            g_ptr_array_add(arr, track_info_copy(rd->info));
        }
    }
    g_list_free(children);
    return arr;
}

void track_list_update_all_tracks(TrackList *tl, GPtrArray *updated_tracks)
{
    if (tl == NULL || updated_tracks == NULL) return;

    GList *children = gtk_container_get_children(GTK_CONTAINER(tl->list_box));
    guint idx = 0;
    for (GList *l = children; l != NULL && idx < updated_tracks->len; l = l->next, idx++) {
        TrackRowData *rd = g_object_get_data(G_OBJECT(l->data), "track-row-data");
        const TrackInfo *src = g_ptr_array_index(updated_tracks, idx);
        if (rd == NULL || src == NULL) continue;

        g_free(rd->info->title);  rd->info->title  = g_strdup(src->title ? src->title : "");
        g_free(rd->info->artist); rd->info->artist = g_strdup(src->artist ? src->artist : "");
        g_free(rd->info->album);  rd->info->album  = g_strdup(src->album ? src->album : "");
        g_free(rd->info->genre);  rd->info->genre  = g_strdup(src->genre ? src->genre : "");
        rd->info->track_num = src->track_num;
        rd->info->year      = src->year;

        gchar num_buf[16];
        g_snprintf(num_buf, sizeof(num_buf), "%d", rd->info->track_num);
        gtk_label_set_text(GTK_LABEL(rd->num_label), rd->info->track_num > 0 ? num_buf : "-");
        gtk_label_set_text(GTK_LABEL(rd->title_label), rd->info->title);
        gtk_label_set_text(GTK_LABEL(rd->artist_label), rd->info->artist);
    }
    g_list_free(children);
}

void track_list_set_progress(TrackList *tl, gdouble pos_sec, gdouble dur_sec)
{
    if (tl == NULL) return;

    gchar pos_buf[16], dur_buf[16];
    format_time(pos_sec, pos_buf, sizeof(pos_buf));
    format_time(dur_sec, dur_buf, sizeof(dur_buf));
    gtk_label_set_text(GTK_LABEL(tl->pos_label), pos_buf);
    gtk_label_set_text(GTK_LABEL(tl->dur_label), dur_buf);

    gdouble max_val = (dur_sec > 0.0) ? dur_sec : 1.0;
    gtk_range_set_range(GTK_RANGE(tl->progress_scale), 0.0, max_val);
    gtk_range_set_value(GTK_RANGE(tl->progress_scale), pos_sec <= max_val ? pos_sec : max_val);
}

TrackInfo *track_list_get_selected(TrackList *tl)
{
    if (tl == NULL) return NULL;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(tl->list_box));
    if (row == NULL) {
        row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(tl->list_box), 0);
        if (row != NULL) {
            gtk_list_box_select_row(GTK_LIST_BOX(tl->list_box), row);
        }
    }
    if (row == NULL) return NULL;

    TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
    return (rd != NULL) ? track_info_copy(rd->info) : NULL;
}

void track_list_select_by_path(TrackList *tl, const gchar *file_path)
{
    if (tl == NULL || file_path == NULL) return;
    GList *children = gtk_container_get_children(GTK_CONTAINER(tl->list_box));
    for (GList *l = children; l != NULL; l = l->next) {
        GtkListBoxRow *row = GTK_LIST_BOX_ROW(l->data);
        TrackRowData *rd = g_object_get_data(G_OBJECT(row), "track-row-data");
        if (rd != NULL && rd->info != NULL && g_strcmp0(rd->info->file_path, file_path) == 0) {
            gtk_list_box_select_row(GTK_LIST_BOX(tl->list_box), row);
            break;
        }
    }
    g_list_free(children);
}

TrackInfo *track_list_select_relative(TrackList *tl, gint delta)
{
    if (tl == NULL || delta == 0) return NULL;

    GtkListBoxRow *cur = gtk_list_box_get_selected_row(GTK_LIST_BOX(tl->list_box));
    gint idx = (cur != NULL) ? gtk_list_box_row_get_index(cur) : -1;
    gint step = (delta > 0) ? 1 : -1;

    while (TRUE) {
        idx += step;
        if (idx < 0) return NULL;

        GtkListBoxRow *next = gtk_list_box_get_row_at_index(GTK_LIST_BOX(tl->list_box), idx);
        if (next == NULL) return NULL;

        if (gtk_widget_get_child_visible(GTK_WIDGET(next))) {
            gtk_list_box_select_row(GTK_LIST_BOX(tl->list_box), next);
            TrackRowData *rd = g_object_get_data(G_OBJECT(next), "track-row-data");
            return (rd != NULL) ? track_info_copy(rd->info) : NULL;
        }
    }
}

void track_list_free(TrackList *tl)
{
    if (tl != NULL) {
        g_free(tl->current_album_name);
        g_free(tl->current_album_dir);
        g_free(tl);
    }
}
