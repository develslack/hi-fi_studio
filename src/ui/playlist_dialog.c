#include "ui/playlist_dialog.h"

typedef struct {
    GtkWidget *radio_existing;
    GtkWidget *existing_combo;
    GtkWidget *radio_new;
    GtkWidget *new_entry;
} AddTrackDialogWidgets;

static void show_error_box(GtkWindow *parent, const gchar *msg)
{
    GtkWidget *err = gtk_message_dialog_new(
        parent, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s", msg);
    gtk_dialog_run(GTK_DIALOG(err));
    gtk_widget_destroy(err);
}

static void on_radio_mode_toggled(GtkToggleButton *btn, gpointer data)
{
    (void)btn;
    AddTrackDialogWidgets *w = (AddTrackDialogWidgets *)data;
    gboolean use_existing = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w->radio_existing));
    gtk_widget_set_sensitive(w->existing_combo, use_existing);
    gtk_widget_set_sensitive(w->new_entry, !use_existing);
    if (!use_existing) {
        gtk_widget_grab_focus(w->new_entry);
    }
}

gchar *playlist_dialog_show_create(GtkWindow *parent, PlaylistManager *pm)
{
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Nueva lista de reproducción — HI-FI Studio",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Crear lista", GTK_RESPONSE_ACCEPT,
        NULL);

    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 400, 150);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content), 14);
    gtk_box_set_spacing(GTK_BOX(content), 8);

    GtkWidget *lbl = gtk_label_new("Nombre de la nueva lista de reproducción:");
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);

    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Ej. Favoritas, Rock Nacional, Viaje...");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);

    gtk_box_pack_start(GTK_BOX(content), lbl,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(content), entry, FALSE, FALSE, 0);
    gtk_widget_show_all(dialog);

    gchar *created_name = NULL;

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *name = g_strdup(gtk_entry_get_text(GTK_ENTRY(entry)));
        g_strstrip(name);

        gchar *err_msg = NULL;
        if (playlist_manager_create_list(pm, name, &err_msg)) {
            created_name = name;
            break;
        }

        show_error_box(GTK_WINDOW(dialog), err_msg ? err_msg : "No se pudo crear la lista.");
        g_free(err_msg);
        g_free(name);
    }

    gtk_widget_destroy(dialog);
    return created_name;
}

gchar *playlist_dialog_show_add_track(GtkWindow *parent, PlaylistManager *pm,
                                      const gchar *track_title, const gchar *file_path)
{
    if (pm == NULL || file_path == NULL || *file_path == '\0') return NULL;

    GPtrArray *existing = playlist_manager_get_names(pm);
    gboolean has_lists = (existing->len > 0);

    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        "Añadir canción a lista — HI-FI Studio",
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        has_lists ? "_Añadir" : "_Crear y añadir", GTK_RESPONSE_ACCEPT,
        NULL);

    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 440, has_lists ? 250 : 180);

    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content), 14);
    gtk_box_set_spacing(GTK_BOX(content), 10);

    gchar *header_markup = g_markup_printf_escaped(
        "<b>Canción seleccionada:</b> %s",
        track_title ? track_title : "(Sin título)");
    GtkWidget *header_lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(header_lbl), header_markup);
    gtk_widget_set_halign(header_lbl, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(header_lbl), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(content), header_lbl, FALSE, FALSE, 0);
    g_free(header_markup);

    gtk_box_pack_start(GTK_BOX(content), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),
                       FALSE, FALSE, 2);

    AddTrackDialogWidgets w = {0};

    if (!has_lists) {
        GtkWidget *info_lbl = gtk_label_new(
            "Aún no existen listas de reproducción creadas.\n"
            "Escribe un nombre para crear una nueva lista y añadir esta canción:");
        gtk_widget_set_halign(info_lbl, GTK_ALIGN_START);
        gtk_label_set_line_wrap(GTK_LABEL(info_lbl), TRUE);

        w.new_entry = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(w.new_entry), "Ej. Mis Favoritas");
        gtk_entry_set_activates_default(GTK_ENTRY(w.new_entry), TRUE);

        gtk_box_pack_start(GTK_BOX(content), info_lbl,    FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(content), w.new_entry, FALSE, FALSE, 0);
    } else {
        GtkWidget *ask_lbl = gtk_label_new("¿A qué lista deseas añadir esta canción?");
        gtk_widget_set_halign(ask_lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(content), ask_lbl, FALSE, FALSE, 0);

        /* Opción 1: Lista existente */
        w.radio_existing = gtk_radio_button_new_with_label(NULL, "Añadir a una lista existente:");
        w.existing_combo = gtk_combo_box_text_new();
        for (guint i = 0; i < existing->len; i++) {
            const gchar *pname = (const gchar *)g_ptr_array_index(existing, i);
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w.existing_combo), pname);
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(w.existing_combo), 0);
        gtk_widget_set_margin_start(w.existing_combo, 22);

        /* Opción 2: Crear nueva lista */
        w.radio_new = gtk_radio_button_new_with_label_from_widget(
            GTK_RADIO_BUTTON(w.radio_existing), "Crear una nueva lista:");
        w.new_entry = gtk_entry_new();
        gtk_entry_set_placeholder_text(GTK_ENTRY(w.new_entry), "Nombre de la nueva lista...");
        gtk_entry_set_activates_default(GTK_ENTRY(w.new_entry), TRUE);
        gtk_widget_set_margin_start(w.new_entry, 22);
        gtk_widget_set_sensitive(w.new_entry, FALSE);

        g_signal_connect(w.radio_existing, "toggled", G_CALLBACK(on_radio_mode_toggled), &w);

        gtk_box_pack_start(GTK_BOX(content), w.radio_existing, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(content), w.existing_combo, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(content), w.radio_new,      FALSE, FALSE, 2);
        gtk_box_pack_start(GTK_BOX(content), w.new_entry,      FALSE, FALSE, 0);
    }

    gtk_widget_show_all(dialog);

    gchar *target_list = NULL;

    while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gboolean creating_new = (!has_lists) ||
                                gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w.radio_new));
        gchar *chosen_name = NULL;

        if (creating_new) {
            chosen_name = g_strdup(gtk_entry_get_text(GTK_ENTRY(w.new_entry)));
            g_strstrip(chosen_name);

            gchar *create_err = NULL;
            if (!playlist_manager_create_list(pm, chosen_name, &create_err)) {
                show_error_box(GTK_WINDOW(dialog),
                               create_err ? create_err : "Nombre de lista inválido.");
                g_free(create_err);
                g_free(chosen_name);
                continue;
            }
        } else {
            chosen_name = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(w.existing_combo));
        }

        gchar *add_err = NULL;
        if (playlist_manager_add_track(pm, chosen_name, file_path, &add_err)) {
            target_list = chosen_name;
            break;
        }

        show_error_box(GTK_WINDOW(dialog),
                       add_err ? add_err : "No se pudo añadir la canción a la lista.");
        g_free(add_err);
        g_free(chosen_name);
    }

    g_ptr_array_unref(existing);
    gtk_widget_destroy(dialog);
    return target_list;
}
