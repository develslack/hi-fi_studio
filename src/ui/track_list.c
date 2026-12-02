#include "ui/track_list.h"
#include <string.h>

typedef struct {
    TrackList *tl;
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
        track_info_clear(rd->info);
        g_free(rd->info);
        g_free(rd);
    }
}

static gboolean is_convertible_format(const gchar *fmt)
{
    if (fmt == NULL) return FALSE;
    const gchar *supported[] = { "MP3", "OGG", "FLAC", "WAV", "M4A", "OPUS", "AAC", "WMA", "APE" };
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

static void on_section_toggled(GtkToggleButton *btn, gpointer data)
{
    if (!gtk_toggle_button_get_active(btn)) return;
    TrackList *tl = (TrackList *)data;
    const gchar *label = gtk_button_get_label(GTK_BUTTON(btn));
    if (tl->callbacks.on_section_changed) {
        tl->callbacks.on_section_changed(label, tl->user_data);
    }
}

static void on_btn_prev(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_prev)  tl->callbacks.on_prev(tl->user_data); }
static void on_btn_play(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_play)  tl->callbacks.on_play(tl->user_data); }
static void on_btn_pause(GtkButton *b, gpointer d) { (void)b; TrackList *tl = d; if (tl->callbacks.on_pause) tl->callbacks.on_pause(tl->user_data); }
static void on_btn_stop(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_stop)  tl->callbacks.on_stop(tl->user_data); }
static void on_btn_next(GtkButton *b, gpointer d)  { (void)b; TrackList *tl = d; if (tl->callbacks.on_next)  tl->callbacks.on_next(tl->user_data); }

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

static void on_row_add_queue_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    TrackRowData *rd = (TrackRowData *)data;
    if (rd->tl->callbacks.on_add_to_queue) {
        rd->tl->callbacks.on_add_to_queue(rd->info, rd->tl->user_data);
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

    GtkWidget *logo = gtk_image_new_from_icon_name("multimedia-audio-player", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(logo), 128);

    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title),
                         "<span size='xx-large' weight='bold'>HI-FI Studio</span>");

    GtkWidget *subtitle = gtk_label_new(
        "Reproductor • Extractor / Conversor (MP3, OGG, FLAC, WAV) • Editor de Etiquetas\n\n"
        "Navega en el panel izquierdo hacia tu carpeta de música, pendrive USB o unidad CD/DVD.");
    gtk_label_set_justify(GTK_LABEL(subtitle), GTK_JUSTIFY_CENTER);

    gtk_box_pack_start(GTK_BOX(box), logo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), subtitle, FALSE, FALSE, 0);

    return box;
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

    /* 1. Barra superior centrada */
    GtkWidget *nav_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(nav_box, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(nav_box), "linked");

    GtkWidget *btn_col = gtk_radio_button_new_with_label(NULL, "Lista de colecciones");
    GtkWidget *btn_q   = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(btn_col), "Cola de reproducción");
    GtkWidget *btn_his = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(btn_col), "Historial");

    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(btn_col), FALSE);
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(btn_q),   FALSE);
    gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(btn_his), FALSE);

    g_signal_connect(btn_col, "toggled", G_CALLBACK(on_section_toggled), tl);
    g_signal_connect(btn_q,   "toggled", G_CALLBACK(on_section_toggled), tl);
    g_signal_connect(btn_his, "toggled", G_CALLBACK(on_section_toggled), tl);

    gtk_box_pack_start(GTK_BOX(nav_box), btn_col, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav_box), btn_q,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav_box), btn_his, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), nav_box, FALSE, FALSE, 0);

    /* 2. Controles de reproducción GRANDES centrados */
    tl->playback_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(tl->playback_revealer),
                                     GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(tl->playback_revealer), FALSE);

    GtkWidget *pb_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(pb_vbox, 4);
    gtk_widget_set_margin_bottom(pb_vbox, 4);

    GtkWidget *transport_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(transport_row, GTK_ALIGN_CENTER);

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

    tl->convert_album_btn = gtk_button_new_with_label("Convertir todo el álbum");
    gtk_button_set_image(GTK_BUTTON(tl->convert_album_btn),
                         gtk_image_new_from_icon_name("audio-x-generic", GTK_ICON_SIZE_BUTTON));
    gtk_button_set_always_show_image(GTK_BUTTON(tl->convert_album_btn), TRUE);
    gtk_widget_set_sensitive(tl->convert_album_btn, FALSE);
    gtk_widget_set_margin_start(tl->convert_album_btn, 16);
    g_signal_connect(tl->convert_album_btn, "clicked", G_CALLBACK(on_btn_convert_album), tl);
    gtk_box_pack_start(GTK_BOX(transport_row), tl->convert_album_btn, FALSE, FALSE, 0);

    /* Fila de tiempo, barra de progreso y volumen */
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

    /* 3. Barra de búsqueda */
    tl->search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    tl->search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(tl->search_entry), "Búsqueda...");
    g_signal_connect(tl->search_entry, "search-changed", G_CALLBACK(on_search_changed), tl);
    gtk_box_pack_start(GTK_BOX(tl->search_box), tl->search_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(tl->container), tl->search_box, FALSE, FALSE, 0);

    /* 4. Stack: Bienvenida vs Lista de pistas */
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
    gtk_widget_set_size_request(h_act, 250, -1);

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
    GtkWidget *btn_queue = gtk_button_new_with_label("Añadir a lista");

    g_signal_connect(btn_conv,  "clicked", G_CALLBACK(on_row_convert_clicked), rd);
    g_signal_connect(btn_share, "clicked", G_CALLBACK(on_row_share_clicked), rd);
    g_signal_connect(btn_queue, "clicked", G_CALLBACK(on_row_add_queue_clicked), rd);

    gtk_box_pack_start(GTK_BOX(actions_box), btn_conv,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions_box), btn_share, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions_box), btn_queue, FALSE, FALSE, 0);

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
