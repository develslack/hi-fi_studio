#include "ui/cover_pane.h"

static void set_generic_cover(CoverPane *cp)
{
    gtk_image_set_from_icon_name(GTK_IMAGE(cp->cover_image),
                                 "media-optical", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(cp->cover_image), 180);
}

static gchar *find_cover_in_folder(const gchar *dir_path)
{
    if (dir_path == NULL) return NULL;

    const gchar *candidates[] = {
        "cover.jpg", "Cover.jpg", "COVER.JPG",
        "cover.png", "Cover.png",
        "folder.jpg", "Folder.jpg", "folder.png",
        "front.jpg", "Front.jpg", "front.png",
        "album.jpg", "album.png"
    };

    for (gsize i = 0; i < G_N_ELEMENTS(candidates); i++) {
        gchar *full = g_build_filename(dir_path, candidates[i], NULL);
        if (g_file_test(full, G_FILE_TEST_IS_REGULAR)) {
            return full;
        }
        g_free(full);
    }
    return NULL;
}

CoverPane *cover_pane_create(void)
{
    CoverPane *cp = g_new0(CoverPane, 1);

    cp->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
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

    GtkWidget *cover_frame = gtk_frame_new(NULL);
    gtk_frame_set_shadow_type(GTK_FRAME(cover_frame), GTK_SHADOW_IN);
    gtk_widget_set_halign(cover_frame, GTK_ALIGN_CENTER);

    cp->cover_image = gtk_image_new();
    set_generic_cover(cp);
    gtk_widget_set_size_request(cp->cover_image, 220, 220);
    gtk_container_add(GTK_CONTAINER(cover_frame), cp->cover_image);
    gtk_box_pack_start(GTK_BOX(cp->container), cover_frame, FALSE, FALSE, 8);

    cp->album_title_label = gtk_label_new("Sin álbum seleccionado");
    gtk_label_set_line_wrap(GTK_LABEL(cp->album_title_label), TRUE);
    gtk_label_set_justify(GTK_LABEL(cp->album_title_label), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->album_title_label, FALSE, FALSE, 0);

    cp->album_meta_label = gtk_label_new("Selecciona una carpeta o unidad a la izquierda");
    gtk_label_set_line_wrap(GTK_LABEL(cp->album_meta_label), TRUE);
    gtk_label_set_justify(GTK_LABEL(cp->album_meta_label), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(cp->container), cp->album_meta_label, FALSE, FALSE, 0);

    return cp;
}

void cover_pane_load_for_folder(CoverPane *cp, const gchar *dir_path,
                                const gchar *album_name, gint track_count)
{
    if (cp == NULL) return;

    gchar *cover_path = find_cover_in_folder(dir_path);
    if (cover_path != NULL) {
        GdkPixbuf *pix = gdk_pixbuf_new_from_file_at_scale(cover_path, 220, 220, TRUE, NULL);
        if (pix != NULL) {
            gtk_image_set_from_pixbuf(GTK_IMAGE(cp->cover_image), pix);
            g_object_unref(pix);
        } else {
            set_generic_cover(cp);
        }
        g_free(cover_path);
    } else {
        set_generic_cover(cp);
    }

    gchar *markup = g_markup_printf_escaped("<b>%s</b>", album_name ? album_name : "Álbum");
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

void cover_pane_free(CoverPane *cp)
{
    g_free(cp);
}
