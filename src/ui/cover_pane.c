#include "ui/cover_pane.h"
#include <math.h>

static void set_generic_cover(CoverPane *cp)
{
    gtk_image_set_from_icon_name(GTK_IMAGE(cp->cover_image),
                                 "media-optical", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(cp->cover_image), 180);
}

static gboolean has_front_suffix(const gchar *lower_name)
{
    return g_str_has_suffix(lower_name, "- front.jpg") ||
           g_str_has_suffix(lower_name, "- front.png") ||
           g_str_has_suffix(lower_name, "- front.jpeg");
}

static gboolean is_standard_cover_name(const gchar *lower_name)
{
    const gchar *standard_names[] = {
        "cover.jpg",  "cover.png",  "cover.jpeg",
        "folder.jpg", "folder.png", "folder.jpeg",
        "front.jpg",  "front.png",  "front.jpeg",
        "album.jpg",  "album.png",  "album.jpeg"
    };

    for (gsize i = 0; i < G_N_ELEMENTS(standard_names); i++) {
        if (g_strcmp0(lower_name, standard_names[i]) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static gchar *find_cover_in_folder(const gchar *dir_path)
{
    if (dir_path == NULL) return NULL;

    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (dir == NULL) return NULL;

    gchar *front_match = NULL;
    gchar *fallback_match = NULL;
    const gchar *entry = NULL;

    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (entry[0] == '.') continue;

        gchar *full = g_build_filename(dir_path, entry, NULL);
        if (!g_file_test(full, G_FILE_TEST_IS_REGULAR)) {
            g_free(full);
            continue;
        }

        gchar *lower = g_utf8_strdown(entry, -1);
        if (lower != NULL) {
            if (front_match == NULL && has_front_suffix(lower)) {
                front_match = full;
                full = NULL;
            } else if (fallback_match == NULL && is_standard_cover_name(lower)) {
                fallback_match = full;
                full = NULL;
            }
            g_free(lower);
        }

        g_free(full);

        if (front_match != NULL) {
            break;
        }
    }

    g_dir_close(dir);

    if (front_match != NULL) {
        g_free(fallback_match);
        return front_match;
    }

    return fallback_match;
}

static void draw_rounded_rect(cairo_t *cr, gdouble x, gdouble y, gdouble w, gdouble h, gdouble r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -G_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0,       G_PI_2);
    cairo_arc(cr, x + r,     y + h - r, r, G_PI_2,  G_PI);
    cairo_arc(cr, x + r,     y + r,     r, G_PI,    3.0 * G_PI_2);
    cairo_close_path(cr);
}

/* Marco metálico estilo equipo Hi-Fi / radiograbador de los 70/80 */
static void draw_vintage_chassis(cairo_t *cr, gint width, gint height,
                                 const gchar *left_title, const gchar *right_title,
                                 gdouble *out_screen_x, gdouble *out_screen_y,
                                 gdouble *out_screen_w, gdouble *out_screen_h)
{
    /* 1. Bisel exterior de aluminio cepillado */
    cairo_pattern_t *bezel = cairo_pattern_create_linear(0.0, 0.0, 0.0, (gdouble)height);
    cairo_pattern_add_color_stop_rgb(bezel, 0.00, 0.84, 0.86, 0.89);
    cairo_pattern_add_color_stop_rgb(bezel, 0.45, 0.68, 0.71, 0.75);
    cairo_pattern_add_color_stop_rgb(bezel, 0.55, 0.58, 0.61, 0.66);
    cairo_pattern_add_color_stop_rgb(bezel, 1.00, 0.76, 0.79, 0.83);

    draw_rounded_rect(cr, 0.5, 0.5, width - 1.0, height - 1.0, 5.0);
    cairo_set_source(cr, bezel);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(bezel);

    cairo_set_source_rgb(cr, 0.25, 0.28, 0.32);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    /* Brillo superior interno del bisel */
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.55);
    cairo_move_to(cr, 5.0, 1.5);
    cairo_line_to(cr, width - 5.0, 1.5);
    cairo_stroke(cr);

    /* Tornillos decorativos en las 4 esquinas */
    const gdouble screw_coords[4][2] = {
        { 5.5, 5.5 },
        { width - 5.5, 5.5 },
        { 5.5, height - 5.5 },
        { width - 5.5, height - 5.5 }
    };
    for (gint i = 0; i < 4; i++) {
        cairo_arc(cr, screw_coords[i][0], screw_coords[i][1], 1.8, 0, 2.0 * G_PI);
        cairo_set_source_rgb(cr, 0.34, 0.37, 0.41);
        cairo_fill(cr);
    }

    /* 2. Ventana oscura hundida */
    gdouble sx = 9.0;
    gdouble sy = 8.0;
    gdouble sw = (gdouble)width - 18.0;
    gdouble sh = (gdouble)height - 16.0;

    draw_rounded_rect(cr, sx - 1.5, sy - 1.5, sw + 3.0, sh + 3.0, 3.0);
    cairo_set_source_rgb(cr, 0.14, 0.16, 0.19);
    cairo_fill(cr);

    draw_rounded_rect(cr, sx, sy, sw, sh, 2.5);
    cairo_set_source_rgb(cr, 0.05, 0.07, 0.09);
    cairo_fill(cr);

    /* 3. Serigrafía superior dentro del visor */
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 7.5);
    cairo_set_source_rgba(cr, 0.78, 0.84, 0.90, 0.85);

    if (left_title != NULL) {
        cairo_move_to(cr, sx + 5.0, sy + 9.5);
        cairo_show_text(cr, left_title);
    }
    if (right_title != NULL) {
        cairo_text_extents_t ext;
        cairo_text_extents(cr, right_title, &ext);
        cairo_move_to(cr, sx + sw - ext.width - 5.0, sy + 9.5);
        cairo_show_text(cr, right_title);
    }

    /* Línea separadora bajo el título */
    cairo_set_source_rgba(cr, 0.60, 0.70, 0.80, 0.20);
    cairo_set_line_width(cr, 0.8);
    cairo_move_to(cr, sx + 4.0, sy + 12.5);
    cairo_line_to(cr, sx + sw - 4.0, sy + 12.5);
    cairo_stroke(cr);

    *out_screen_x = sx;
    *out_screen_y = sy;
    *out_screen_w = sw;
    *out_screen_h = sh;
}

static void draw_glass_sheen(cairo_t *cr, gdouble sx, gdouble sy, gdouble sw, gdouble sh)
{
    cairo_pattern_t *sheen = cairo_pattern_create_linear(sx, sy, sx, sy + sh * 0.45);
    cairo_pattern_add_color_stop_rgba(sheen, 0.0, 1.0, 1.0, 1.0, 0.09);
    cairo_pattern_add_color_stop_rgba(sheen, 1.0, 1.0, 1.0, 1.0, 0.00);
    draw_rounded_rect(cr, sx, sy, sw, sh * 0.45, 2.5);
    cairo_set_source(cr, sheen);
    cairo_fill(cr);
    cairo_pattern_destroy(sheen);
}

static gboolean on_meters_decay_timeout(gpointer data)
{
    CoverPane *cp = (CoverPane *)data;
    gboolean any_active = FALSE;

    for (gint i = 0; i < AUDIO_SPECTRUM_BANDS; i++) {
        if (cp->spec_bars[i] > 0.005) {
            cp->spec_bars[i] *= 0.80;
            any_active = TRUE;
        } else {
            cp->spec_bars[i] = 0.0;
        }

        if (cp->spec_peaks[i] > 0.005) {
            cp->spec_peaks[i] -= 0.018;
            if (cp->spec_peaks[i] < cp->spec_bars[i]) {
                cp->spec_peaks[i] = cp->spec_bars[i];
            }
            any_active = TRUE;
        } else {
            cp->spec_peaks[i] = 0.0;
        }
    }

    if (cp->vu_left > 0.005) {
        cp->vu_left *= 0.78;
        any_active = TRUE;
    } else {
        cp->vu_left = 0.0;
    }

    if (cp->vu_right > 0.005) {
        cp->vu_right *= 0.78;
        any_active = TRUE;
    } else {
        cp->vu_right = 0.0;
    }

    if (cp->vu_left_peak > 0.005) {
        cp->vu_left_peak -= 0.016;
        if (cp->vu_left_peak < cp->vu_left) cp->vu_left_peak = cp->vu_left;
        any_active = TRUE;
    } else {
        cp->vu_left_peak = 0.0;
    }

    if (cp->vu_right_peak > 0.005) {
        cp->vu_right_peak -= 0.016;
        if (cp->vu_right_peak < cp->vu_right) cp->vu_right_peak = cp->vu_right;
        any_active = TRUE;
    } else {
        cp->vu_right_peak = 0.0;
    }

    if (cp->spectrum_area != NULL) gtk_widget_queue_draw(cp->spectrum_area);
    if (cp->vu_area != NULL)       gtk_widget_queue_draw(cp->vu_area);

    if (!any_active) {
        cp->decay_timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_spectrum_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    CoverPane *cp = (CoverPane *)data;
    gint width  = gtk_widget_get_allocated_width(widget);
    gint height = gtk_widget_get_allocated_height(widget);

    gdouble sx = 0, sy = 0, sw = 0, sh = 0;
    draw_vintage_chassis(cr, width, height, "SPECTRUM ANALYZER", "24-BAND",
                         &sx, &sy, &sw, &sh);

    gdouble plot_x = sx + 5.0;
    gdouble plot_y = sy + 15.0;
    gdouble plot_w = sw - 10.0;
    gdouble plot_h = sh - 26.0;
    if (plot_w <= 10.0 || plot_h <= 10.0) return FALSE;

    gdouble col_gap = 1.6;
    gdouble bar_w = (plot_w - col_gap * (AUDIO_SPECTRUM_BANDS - 1)) / (gdouble)AUDIO_SPECTRUM_BANDS;
    if (bar_w < 2.0) bar_w = 2.0;

    const gint num_segs = 14;
    gdouble seg_gap = 1.0;
    gdouble seg_h = (plot_h - seg_gap * (num_segs - 1)) / (gdouble)num_segs;
    if (seg_h < 1.2) seg_h = 1.2;

    for (gint i = 0; i < AUDIO_SPECTRUM_BANDS; i++) {
        gdouble x = plot_x + i * (bar_w + col_gap);
        gdouble val = CLAMP(cp->spec_bars[i], 0.0, 1.0);
        gint lit_segs = (gint)round(val * num_segs);
        gint peak_seg = (gint)round(CLAMP(cp->spec_peaks[i], 0.0, 1.0) * num_segs) - 1;

        for (gint s = 0; s < num_segs; s++) {
            gdouble y = plot_y + plot_h - ((s + 1) * seg_h + s * seg_gap);
            gboolean is_lit  = (s < lit_segs);
            gboolean is_peak = (s == peak_seg && peak_seg >= 0);

            if (s >= 11) {
                /* Zona roja alta (+dB) */
                if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.98, 0.24, 0.22);
                else                   cairo_set_source_rgba(cr, 0.35, 0.10, 0.10, 0.35);
            } else if (s >= 8) {
                /* Zona ámbar */
                if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.98, 0.76, 0.15);
                else                   cairo_set_source_rgba(cr, 0.34, 0.26, 0.08, 0.35);
            } else {
                /* Zona verde VFD Hi-Fi */
                if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.10, 0.88, 0.56);
                else                   cairo_set_source_rgba(cr, 0.07, 0.28, 0.20, 0.35);
            }

            if (is_peak && !is_lit) {
                cairo_set_source_rgb(cr, 0.88, 0.97, 1.0);
            }

            cairo_rectangle(cr, x, y, bar_w, seg_h);
            cairo_fill(cr);
        }
    }

    /* Etiquetas de frecuencia inferiores */
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 6.5);
    cairo_set_source_rgba(cr, 0.68, 0.75, 0.82, 0.80);

    const gchar *freq_marks[] = { "60Hz", "250Hz", "1kHz", "4kHz", "16kHz" };
    for (gint m = 0; m < 5; m++) {
        cairo_text_extents_t ext;
        cairo_text_extents(cr, freq_marks[m], &ext);
        gdouble frac = (gdouble)m / 4.0;
        gdouble tx = plot_x + frac * (plot_w - ext.width);
        cairo_move_to(cr, tx, sy + sh - 2.5);
        cairo_show_text(cr, freq_marks[m]);
    }

    draw_glass_sheen(cr, sx, sy, sw, sh);
    return FALSE;
}

static void draw_horizontal_vu_channel(cairo_t *cr, const gchar *ch_label,
                                       gdouble x, gdouble y, gdouble w, gdouble h,
                                       gdouble level, gdouble peak)
{
    /* Etiqueta de canal (L / R) */
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 9.5);
    cairo_set_source_rgb(cr, 0.92, 0.95, 0.98);
    cairo_move_to(cr, x, y + h - 1.5);
    cairo_show_text(cr, ch_label);

    gdouble bar_x = x + 13.0;
    gdouble bar_w = w - 13.0;
    if (bar_w <= 10.0) return;

    const gint num_segs = 26;
    gdouble seg_gap = 1.4;
    gdouble seg_w = (bar_w - seg_gap * (num_segs - 1)) / (gdouble)num_segs;
    if (seg_w < 1.5) seg_w = 1.5;

    gint lit_segs = (gint)round(CLAMP(level, 0.0, 1.0) * num_segs);
    gint peak_seg = (gint)round(CLAMP(peak,  0.0, 1.0) * num_segs) - 1;

    for (gint s = 0; s < num_segs; s++) {
        gdouble sx = bar_x + s * (seg_w + seg_gap);
        gboolean is_lit  = (s < lit_segs);
        gboolean is_peak = (s == peak_seg && peak_seg >= 0);

        if (s >= 21) {
            /* Zona roja (+1 a +3 dB) */
            if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.98, 0.22, 0.20);
            else                   cairo_set_source_rgba(cr, 0.36, 0.09, 0.09, 0.45);
        } else if (s >= 17) {
            /* Zona ámbar (-3 a 0 dB) */
            if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.98, 0.78, 0.16);
            else                   cairo_set_source_rgba(cr, 0.35, 0.27, 0.07, 0.45);
        } else {
            /* Zona verde esmeralda (-20 a -5 dB) */
            if (is_lit || is_peak) cairo_set_source_rgb(cr, 0.12, 0.88, 0.50);
            else                   cairo_set_source_rgba(cr, 0.07, 0.28, 0.18, 0.45);
        }

        if (is_peak && !is_lit) {
            if (s >= 21) cairo_set_source_rgb(cr, 1.0, 0.45, 0.45);
            else         cairo_set_source_rgb(cr, 0.90, 0.98, 1.0);
        }

        cairo_rectangle(cr, sx, y, seg_w, h);
        cairo_fill(cr);
    }
}

static gboolean on_vu_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    CoverPane *cp = (CoverPane *)data;
    gint width  = gtk_widget_get_allocated_width(widget);
    gint height = gtk_widget_get_allocated_height(widget);

    gdouble sx = 0, sy = 0, sw = 0, sh = 0;
    draw_vintage_chassis(cr, width, height, "STEREO VU LEVEL", "dB",
                         &sx, &sy, &sw, &sh);

    gdouble inner_x = sx + 5.0;
    gdouble inner_w = sw - 10.0;

    /* Canal Izquierdo (L) arriba */
    gdouble l_y = sy + 16.0;
    gdouble bar_h = 11.0;
    draw_horizontal_vu_channel(cr, "L", inner_x, l_y, inner_w, bar_h,
                               cp->vu_left, cp->vu_left_peak);

    /* Regla central en dB entre L y R (estilo radiograbador 70/80) */
    gdouble scale_y = l_y + bar_h + 9.0;
    gdouble scale_x = inner_x + 13.0;
    gdouble scale_w = inner_w - 13.0;

    typedef struct {
        const gchar *label;
        gdouble pos;
        gboolean is_red;
    } DbTick;

    const DbTick ticks[] = {
        { "-20", 0.08, FALSE },
        { "-10", 0.34, FALSE },
        { "-7",  0.50, FALSE },
        { "-5",  0.62, FALSE },
        { "-3",  0.72, FALSE },
        { "0",   0.82, TRUE  },
        { "+3",  0.96, TRUE  }
    };

    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 6.8);

    for (gsize i = 0; i < G_N_ELEMENTS(ticks); i++) {
        gdouble tx = scale_x + ticks[i].pos * scale_w;
        if (ticks[i].is_red) {
            cairo_set_source_rgb(cr, 0.96, 0.32, 0.30);
        } else {
            cairo_set_source_rgba(cr, 0.78, 0.84, 0.90, 0.85);
        }

        cairo_text_extents_t ext;
        cairo_text_extents(cr, ticks[i].label, &ext);
        cairo_move_to(cr, tx - (ext.width * 0.5), scale_y);
        cairo_show_text(cr, ticks[i].label);
    }

    /* Canal Derecho (R) abajo */
    gdouble r_y = scale_y + 3.0;
    draw_horizontal_vu_channel(cr, "R", inner_x, r_y, inner_w, bar_h,
                               cp->vu_right, cp->vu_right_peak);

    draw_glass_sheen(cr, sx, sy, sw, sh);
    return FALSE;
}

static void on_preview_update(GtkFileChooser *chooser, gpointer data)
{
    GtkImage *preview = GTK_IMAGE(data);
    gchar *filename = gtk_file_chooser_get_preview_filename(chooser);
    gboolean have_preview = FALSE;

    if (filename != NULL) {
        GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(filename, 180, 180, TRUE, NULL);
        if (pix != NULL) {
            gtk_image_set_from_pixbuf(preview, pix);
            g_object_unref(pix);
            have_preview = TRUE;
        }
        g_free(filename);
    }

    gtk_file_chooser_set_preview_widget_active(chooser, have_preview);
}

static void choose_and_save_cover(CoverPane *cp)
{
    if (cp == NULL || cp->current_dir_path == NULL ||
        !g_file_test(cp->current_dir_path, G_FILE_TEST_IS_DIR)) {
        return;
    }

    GtkWidget *toplevel = gtk_widget_get_toplevel(cp->container);
    GtkWindow *parent = GTK_IS_WINDOW(toplevel) ? GTK_WINDOW(toplevel) : NULL;

    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Seleccionar imagen de carátula — HI-FI Studio",
        parent,
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar carátula", GTK_RESPONSE_ACCEPT,
        NULL);

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Imágenes (JPG, PNG, WEBP)");
    gtk_file_filter_add_pattern(filter, "*.jpg");
    gtk_file_filter_add_pattern(filter, "*.JPG");
    gtk_file_filter_add_pattern(filter, "*.jpeg");
    gtk_file_filter_add_pattern(filter, "*.JPEG");
    gtk_file_filter_add_pattern(filter, "*.png");
    gtk_file_filter_add_pattern(filter, "*.PNG");
    gtk_file_filter_add_pattern(filter, "*.webp");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);

    GtkWidget *preview = gtk_image_new();
    gtk_file_chooser_set_preview_widget(GTK_FILE_CHOOSER(dialog), preview);
    g_signal_connect(dialog, "update-preview", G_CALLBACK(on_preview_update), preview);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *src_file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (src_file != NULL) {
            GError *err = NULL;
            GdkPixbuf *pix = gdk_pixbuf_new_from_file(src_file, &err);
            if (pix != NULL) {
                gboolean is_png = g_str_has_suffix(src_file, ".png") ||
                                  g_str_has_suffix(src_file, ".PNG");
                gchar *safe_album = g_strdup(cp->current_album_name ? cp->current_album_name : "Album");
                for (gchar *p = safe_album; *p != '\0'; p++) {
                    if (*p == '/' || *p == '\\') *p = '-';
                }

                gchar *dest_name = g_strdup_printf("%s - front.%s",
                                                   safe_album, is_png ? "png" : "jpg");
                gchar *dest_path = g_build_filename(cp->current_dir_path, dest_name, NULL);

                gboolean saved = is_png
                    ? gdk_pixbuf_save(pix, dest_path, "png", &err, NULL)
                    : gdk_pixbuf_save(pix, dest_path, "jpeg", &err, "quality", "92", NULL);

                if (saved) {
                    cover_pane_load_for_folder(cp, cp->current_dir_path,
                                               cp->current_album_name, cp->current_track_count);
                } else {
                    GtkWidget *edlg = gtk_message_dialog_new(
                        parent, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                        "No se pudo guardar la carátula:\n%s",
                        err ? err->message : "Verifica permisos de escritura en la carpeta.");
                    gtk_dialog_run(GTK_DIALOG(edlg));
                    gtk_widget_destroy(edlg);
                    g_clear_error(&err);
                }

                g_free(dest_path);
                g_free(dest_name);
                g_free(safe_album);
                g_object_unref(pix);
            } else {
                g_clear_error(&err);
            }
            g_free(src_file);
        }
    }

    gtk_widget_destroy(dialog);
}

static gboolean on_cover_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    (void)widget;
    if (event->type == GDK_BUTTON_PRESS && event->button == 1) {
        choose_and_save_cover((CoverPane *)data);
        return TRUE;
    }
    return FALSE;
}

static void on_change_cover_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    choose_and_save_cover((CoverPane *)data);
}

CoverPane *cover_pane_create(void)
{
    CoverPane *cp = g_new0(CoverPane, 1);

    cp->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(cp->container, 12);
    gtk_widget_set_margin_end(cp->container, 12);
    gtk_widget_set_margin_top(cp->container, 10);
    gtk_widget_set_margin_bottom(cp->container, 10);

    cp->now_playing_label = gtk_label_new("Ningún archivo en reproducción.");
    gtk_widget_set_halign(cp->now_playing_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(cp->now_playing_label), TRUE);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->now_playing_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cp->container), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),
                       FALSE, FALSE, 2);

    cp->cover_event_box = gtk_event_box_new();
    gtk_widget_set_tooltip_text(cp->cover_event_box, "Haz clic para asignar o cambiar la carátula del álbum");
    g_signal_connect(cp->cover_event_box, "button-press-event",
                     G_CALLBACK(on_cover_button_press), cp);

    GtkWidget *cover_frame = gtk_frame_new(NULL);
    gtk_frame_set_shadow_type(GTK_FRAME(cover_frame), GTK_SHADOW_IN);
    gtk_widget_set_halign(cover_frame, GTK_ALIGN_CENTER);

    cp->cover_image = gtk_image_new();
    set_generic_cover(cp);
    gtk_widget_set_size_request(cp->cover_image, 220, 220);
    gtk_container_add(GTK_CONTAINER(cover_frame), cp->cover_image);
    gtk_container_add(GTK_CONTAINER(cp->cover_event_box), cover_frame);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->cover_event_box, FALSE, FALSE, 4);

    cp->album_title_label = gtk_label_new("Sin álbum seleccionado");
    gtk_label_set_line_wrap(GTK_LABEL(cp->album_title_label), TRUE);
    gtk_label_set_justify(GTK_LABEL(cp->album_title_label), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->album_title_label, FALSE, FALSE, 0);

    cp->album_meta_label = gtk_label_new("Selecciona una carpeta o unidad a la izquierda");
    gtk_label_set_line_wrap(GTK_LABEL(cp->album_meta_label), TRUE);
    gtk_label_set_justify(GTK_LABEL(cp->album_meta_label), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->album_meta_label, FALSE, FALSE, 0);

    cp->change_cover_btn = gtk_button_new_with_label("Cambiar carátula...");
    gtk_widget_set_halign(cp->change_cover_btn, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(cp->change_cover_btn, FALSE);
    g_signal_connect(cp->change_cover_btn, "clicked", G_CALLBACK(on_change_cover_clicked), cp);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->change_cover_btn, FALSE, FALSE, 2);

    /* 1. Analizador de espectro con bisel metálico estilo Hi-Fi */
    cp->spectrum_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(cp->spectrum_area, 236, 92);
    gtk_widget_set_halign(cp->spectrum_area, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(cp->spectrum_area, 4);
    gtk_widget_set_tooltip_text(cp->spectrum_area, "Analizador de espectro Hi-Fi (24 bandas)");
    g_signal_connect(cp->spectrum_area, "draw", G_CALLBACK(on_spectrum_draw), cp);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->spectrum_area, FALSE, FALSE, 2);

    /* 2. Vúmetro horizontal estéreo L/R estilo radiograbador de los 70/80 */
    cp->vu_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(cp->vu_area, 236, 72);
    gtk_widget_set_halign(cp->vu_area, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(cp->vu_area, "Vúmetro estéreo L / R (dB)");
    g_signal_connect(cp->vu_area, "draw", G_CALLBACK(on_vu_draw), cp);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->vu_area, FALSE, FALSE, 2);

    return cp;
}

void cover_pane_load_for_folder(CoverPane *cp, const gchar *dir_path,
                                const gchar *album_name, gint track_count)
{
    if (cp == NULL) return;

    g_free(cp->current_dir_path);
    g_free(cp->current_cover_path);
    g_free(cp->current_album_name);
    cp->current_dir_path    = g_strdup(dir_path);
    cp->current_cover_path  = NULL;
    cp->current_album_name  = g_strdup(album_name ? album_name : "Álbum");
    cp->current_track_count = track_count;

    gboolean valid_dir = (dir_path != NULL && g_file_test(dir_path, G_FILE_TEST_IS_DIR));
    gtk_widget_set_sensitive(cp->change_cover_btn, valid_dir);

    gchar *cover_path = find_cover_in_folder(dir_path);
    if (cover_path != NULL) {
        GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(cover_path, 220, 220, TRUE, NULL);
        if (pix != NULL) {
            gtk_image_set_from_pixbuf(GTK_IMAGE(cp->cover_image), pix);
            g_object_unref(pix);
            cp->current_cover_path = cover_path;
        } else {
            set_generic_cover(cp);
            g_free(cover_path);
        }
    } else {
        set_generic_cover(cp);
    }

    gchar *markup = g_markup_printf_escaped("<b>%s</b>", cp->current_album_name);
    gtk_label_set_markup(GTK_LABEL(cp->album_title_label), markup);
    g_free(markup);

    gchar *meta = g_strdup_printf("%d pista%s encontrada%s",
                                  track_count,
                                  track_count == 1 ? "" : "s",
                                  track_count == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(cp->album_meta_label), meta);
    g_free(meta);
}

void cover_pane_set_now_playing(CoverPane *cp, const gchar *text)
{
    if (cp != NULL && cp->now_playing_label != NULL) {
        gtk_label_set_text(GTK_LABEL(cp->now_playing_label), text);
    }
}

const gchar *cover_pane_get_current_cover_path(const CoverPane *cp)
{
    return (cp != NULL) ? cp->current_cover_path : NULL;
}

void cover_pane_update_spectrum(CoverPane *cp, const gdouble *levels, gint num_bands)
{
    if (cp == NULL || levels == NULL) return;

    gint count = MIN(num_bands, AUDIO_SPECTRUM_BANDS);
    gboolean has_energy = FALSE;

    for (gint i = 0; i < count; i++) {
        gdouble val = CLAMP(levels[i], 0.0, 1.0);
        if (val >= cp->spec_bars[i]) {
            cp->spec_bars[i] = val;
        } else {
            cp->spec_bars[i] = (cp->spec_bars[i] * 0.65) + (val * 0.35);
        }

        if (cp->spec_bars[i] >= cp->spec_peaks[i]) {
            cp->spec_peaks[i] = cp->spec_bars[i];
        }
        if (cp->spec_bars[i] > 0.005 || cp->spec_peaks[i] > 0.005) {
            has_energy = TRUE;
        }
    }

    if (has_energy && cp->decay_timer_id == 0) {
        cp->decay_timer_id = g_timeout_add(35, on_meters_decay_timeout, cp);
    }

    if (cp->spectrum_area != NULL) {
        gtk_widget_queue_draw(cp->spectrum_area);
    }
}

void cover_pane_update_vu(CoverPane *cp, gdouble left_norm, gdouble right_norm)
{
    if (cp == NULL) return;

    gdouble l = CLAMP(left_norm,  0.0, 1.0);
    gdouble r = CLAMP(right_norm, 0.0, 1.0);

    cp->vu_left  = (l >= cp->vu_left)  ? l : (cp->vu_left  * 0.55 + l * 0.45);
    cp->vu_right = (r >= cp->vu_right) ? r : (cp->vu_right * 0.55 + r * 0.45);

    if (cp->vu_left >= cp->vu_left_peak)   cp->vu_left_peak  = cp->vu_left;
    if (cp->vu_right >= cp->vu_right_peak) cp->vu_right_peak = cp->vu_right;

    if ((cp->vu_left > 0.005 || cp->vu_right > 0.005) && cp->decay_timer_id == 0) {
        cp->decay_timer_id = g_timeout_add(35, on_meters_decay_timeout, cp);
    }

    if (cp->vu_area != NULL) {
        gtk_widget_queue_draw(cp->vu_area);
    }
}

void cover_pane_reset_meters(CoverPane *cp)
{
    if (cp == NULL) return;
    for (gint i = 0; i < AUDIO_SPECTRUM_BANDS; i++) {
        cp->spec_bars[i] = 0.0;
    }
    cp->vu_left  = 0.0;
    cp->vu_right = 0.0;

    if (cp->decay_timer_id == 0) {
        cp->decay_timer_id = g_timeout_add(35, on_meters_decay_timeout, cp);
    }
    if (cp->spectrum_area != NULL) gtk_widget_queue_draw(cp->spectrum_area);
    if (cp->vu_area != NULL)       gtk_widget_queue_draw(cp->vu_area);
}

void cover_pane_free(CoverPane *cp)
{
    if (cp != NULL) {
        if (cp->decay_timer_id > 0) {
            g_source_remove(cp->decay_timer_id);
            cp->decay_timer_id = 0;
        }
        g_free(cp->current_dir_path);
        g_free(cp->current_cover_path);
        g_free(cp->current_album_name);
        g_free(cp);
    }
}
