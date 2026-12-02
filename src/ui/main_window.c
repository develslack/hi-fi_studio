#include "ui/main_window.h"
#include "ui/converter_dialog.h"
#include "modules/tagger.h"
#include <string.h>

static gchar *detect_audio_format(const gchar *filename)
{
    const gchar *dot = strrchr(filename, '.');
    if (dot == NULL || dot[1] == '\0') return NULL;

    const gchar *ext = dot + 1;
    const gchar *audio_exts[] = { "mp3", "ogg", "flac", "wav", "m4a", "opus", "aac", "wma", "ape" };
    for (gsize i = 0; i < G_N_ELEMENTS(audio_exts); i++) {
        if (g_ascii_strcasecmp(ext, audio_exts[i]) == 0) {
            return g_ascii_strup(ext, -1);
        }
    }
    return NULL;
}

static gint compare_filenames(gconstpointer a, gconstpointer b)
{
    return g_utf8_collate((const gchar *)a, (const gchar *)b);
}

static void start_playing_track(MainWindow *mw, const TrackInfo *info)
{
    if (mw == NULL || info == NULL || info->file_path == NULL) return;

    if (audio_engine_play_file(mw->audio_engine, info->file_path)) {
        gchar *status = g_strdup_printf("Reproduciendo:\n%s", info->title ? info->title : "");
        cover_pane_set_now_playing(mw->cover_pane, status);
        g_free(status);
    }
}

static void load_audio_folder(MainWindow *mw, const gchar *dir_path)
{
    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (dir == NULL) return;

    GList *audio_files = NULL;
    const gchar *entry = NULL;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        gchar *fmt = detect_audio_format(entry);
        if (fmt != NULL) {
            audio_files = g_list_prepend(audio_files, g_strdup(entry));
            g_free(fmt);
        }
    }
    g_dir_close(dir);

    gchar *folder_name = g_path_get_basename(dir_path);

    if (audio_files == NULL) {
        track_list_show_welcome(mw->track_list);
        cover_pane_load_for_folder(mw->cover_pane, dir_path, folder_name, 0);
        g_free(folder_name);
        return;
    }

    audio_files = g_list_sort(audio_files, compare_filenames);
    track_list_begin_album(mw->track_list, folder_name, dir_path);

    gchar *detected_album = NULL;
    gint fallback_num = 1;

    for (GList *l = audio_files; l != NULL; l = l->next) {
        gchar *fname = (gchar *)l->data;
        gchar *full = g_build_filename(dir_path, fname, NULL);
        gchar *fmt = detect_audio_format(fname);

        gchar *fallback_title = g_strdup(fname);
        gchar *dot = strrchr(fallback_title, '.');
        if (dot != NULL) *dot = '\0';

        AudioTags tags = {0};
        tagger_read(full, &tags);

        if (detected_album == NULL && tags.album != NULL) {
            detected_album = g_strdup(tags.album);
        }

        gchar dur_buf[16];
        if (tags.duration_sec > 0) {
            g_snprintf(dur_buf, sizeof(dur_buf), "%d:%02d",
                       tags.duration_sec / 60, tags.duration_sec % 60);
        } else {
            g_strlcpy(dur_buf, "0:00", sizeof(dur_buf));
        }

        TrackInfo info = {
            .title     = tags.title  ? tags.title  : fallback_title,
            .artist    = tags.artist ? tags.artist : "Artista desconocido",
            .album     = tags.album  ? tags.album  : folder_name,
            .format    = fmt,
            .track_num = (tags.track_num > 0) ? tags.track_num : fallback_num,
            .genre     = tags.genre  ? tags.genre  : "",
            .year      = tags.year,
            .duration  = dur_buf,
            .file_path = full
        };
        track_list_add_track(mw->track_list, &info);
        fallback_num++;

        audio_tags_clear(&tags);
        g_free(fallback_title);
        g_free(fmt);
        g_free(full);
        g_free(fname);
    }

    cover_pane_load_for_folder(mw->cover_pane, dir_path,
                               detected_album ? detected_album : folder_name,
                               fallback_num - 1);

    g_free(detected_album);
    g_list_free(audio_files);
    g_free(folder_name);
}

/* --- Callbacks del motor de audio --- */
static void handle_audio_progress(gdouble pos_sec, gdouble dur_sec, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    track_list_set_progress(mw->track_list, pos_sec, dur_sec);
}

static void handle_audio_eos(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *next = track_list_select_relative(mw->track_list, +1);
    if (next != NULL) {
        start_playing_track(mw, next);
        track_info_clear(next);
        g_free(next);
    } else {
        track_list_set_progress(mw->track_list, 0.0, 0.0);
        cover_pane_set_now_playing(mw->cover_pane, "Ningún archivo en reproducción.");
    }
}

static void handle_audio_error(const gchar *message, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *txt = g_strdup_printf("Error de audio:\n%s", message ? message : "Desconocido");
    cover_pane_set_now_playing(mw->cover_pane, txt);
    g_free(txt);
}

/* --- Callbacks de transporte --- */
static void handle_play(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *sel = track_list_get_selected(mw->track_list);
    if (sel == NULL) return;

    if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PAUSED &&
        g_strcmp0(audio_engine_get_current_file(mw->audio_engine), sel->file_path) == 0) {
        audio_engine_resume(mw->audio_engine);
        gchar *status = g_strdup_printf("Reproduciendo:\n%s", sel->title ? sel->title : "");
        cover_pane_set_now_playing(mw->cover_pane, status);
        g_free(status);
    } else {
        start_playing_track(mw, sel);
    }

    track_info_clear(sel);
    g_free(sel);
}

static void handle_pause(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PLAYING) {
        audio_engine_pause(mw->audio_engine);
        cover_pane_set_now_playing(mw->cover_pane, "En pausa.");
    } else if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PAUSED) {
        handle_play(user_data);
    }
}

static void handle_stop(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    audio_engine_stop(mw->audio_engine);
    cover_pane_set_now_playing(mw->cover_pane, "Ningún archivo en reproducción.");
}

static void handle_prev(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *prev = track_list_select_relative(mw->track_list, -1);
    if (prev != NULL) {
        start_playing_track(mw, prev);
        track_info_clear(prev);
        g_free(prev);
    }
}

static void handle_next(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *next = track_list_select_relative(mw->track_list, +1);
    if (next != NULL) {
        start_playing_track(mw, next);
        track_info_clear(next);
        g_free(next);
    }
}

static void handle_seek(gdouble seconds, gpointer user_data)
{
    audio_engine_seek(((MainWindow *)user_data)->audio_engine, seconds);
}

static void handle_volume_changed(gdouble volume, gpointer user_data)
{
    audio_engine_set_volume(((MainWindow *)user_data)->audio_engine, volume);
}

/* --- Resto de callbacks de interfaz --- */
static void handle_folder_selected(const gchar *dir_path, gpointer user_data)
{
    load_audio_folder((MainWindow *)user_data, dir_path);
}

static void handle_open_files(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Seleccionar carpeta de álbum",
        GTK_WINDOW(mw->window),
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Abrir", GTK_RESPONSE_ACCEPT,
        NULL);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (folder != NULL) {
            file_browser_pane_open_dir(mw->file_browser, folder);
            load_audio_folder(mw, folder);
            g_free(folder);
        }
    }
    gtk_widget_destroy(dialog);
}

static void handle_quit(gpointer user_data)
{
    gtk_widget_destroy(((MainWindow *)user_data)->window);
}

static void handle_toggle_search(gboolean visible, gpointer user_data)
{
    track_list_set_search_visible(((MainWindow *)user_data)->track_list, visible);
}

static void handle_toggle_tag_editor(gboolean visible, gpointer user_data)
{
    tag_editor_pane_set_visible(((MainWindow *)user_data)->tag_editor, visible);
}

static void handle_open_converter_menu(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    converter_dialog_show(GTK_WINDOW(mw->window),
                          mw->track_list->current_album_name,
                          mw->track_list->current_album_dir,
                          TRUE);
}

static void handle_track_selected(const TrackInfo *info, gpointer user_data)
{
    tag_editor_pane_load_track(((MainWindow *)user_data)->tag_editor, info);
}

static void handle_track_activated(const TrackInfo *info, gpointer user_data)
{
    start_playing_track((MainWindow *)user_data, info);
}

static void handle_convert_track(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    converter_dialog_show(GTK_WINDOW(mw->window), info->title, info->file_path, FALSE);
}

static void handle_convert_album(const gchar *album_name, const gchar *album_dir, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    converter_dialog_show(GTK_WINDOW(mw->window), album_name, album_dir, TRUE);
}

static void handle_share_track(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (info->file_path != NULL) {
        gtk_clipboard_set_text(cb, info->file_path, -1);
    }
    GtkWidget *msg = gtk_message_dialog_new(
        GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Ruta de '%s' copiada al portapapeles para compartir:\n%s",
        info->title ? info->title : "",
        info->file_path ? info->file_path : "");
    gtk_dialog_run(GTK_DIALOG(msg));
    gtk_widget_destroy(msg);
}

static void handle_add_to_queue(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *msg = g_strdup_printf("Añadida a la cola:\n%s", info->title ? info->title : "");
    cover_pane_set_now_playing(mw->cover_pane, msg);
    g_free(msg);
}

static void handle_tags_saved(const TrackInfo *updated_info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *sel = track_list_get_selected(mw->track_list);
    if (sel == NULL) return;

    AudioTags tags = {
        .title     = updated_info->title,
        .artist    = updated_info->artist,
        .album     = updated_info->album,
        .genre     = updated_info->genre,
        .track_num = updated_info->track_num,
        .year      = updated_info->year
    };

    gchar *err_msg = NULL;
    if (tagger_write(sel->file_path, &tags, &err_msg)) {
        track_list_update_selected(mw->track_list, updated_info);
        gchar *ok_msg = g_strdup_printf("Etiquetas guardadas:\n%s",
                                        updated_info->title ? updated_info->title : "");
        cover_pane_set_now_playing(mw->cover_pane, ok_msg);
        g_free(ok_msg);
    } else {
        GtkWidget *dlg = gtk_message_dialog_new(
            GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
            "No se pudieron guardar las etiquetas:\n%s",
            err_msg ? err_msg : "Error desconocido");
        gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
        g_free(err_msg);
    }

    track_info_clear(sel);
    g_free(sel);
}

static void on_window_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    MainWindow *mw = (MainWindow *)user_data;
    audio_engine_free(mw->audio_engine);
    menu_toolbar_free(mw->menu_toolbar);
    file_browser_pane_free(mw->file_browser);
    track_list_free(mw->track_list);
    tag_editor_pane_free(mw->tag_editor);
    cover_pane_free(mw->cover_pane);
    g_free(mw);
}

MainWindow *main_window_create(GtkApplication *app)
{
    MainWindow *mw = g_new0(MainWindow, 1);

    mw->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(mw->window), "HI-FI Studio");
    gtk_window_set_default_size(GTK_WINDOW(mw->window), 1320, 760);
    g_signal_connect(mw->window, "destroy", G_CALLBACK(on_window_destroy), mw);

    AudioEngineCallbacks ae_cbs = {
        .on_progress = handle_audio_progress,
        .on_eos      = handle_audio_eos,
        .on_error    = handle_audio_error
    };
    mw->audio_engine = audio_engine_create(&ae_cbs, mw);

    GtkWidget *root_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(mw->window), root_vbox);

    MenuToolbarCallbacks mt_cbs = {
        .on_open_files        = handle_open_files,
        .on_quit              = handle_quit,
        .on_toggle_search     = handle_toggle_search,
        .on_toggle_tag_editor = handle_toggle_tag_editor,
        .on_open_converter    = handle_open_converter_menu
    };
    mw->menu_toolbar = menu_toolbar_create(&mt_cbs, mw);
    gtk_box_pack_start(GTK_BOX(root_vbox), mw->menu_toolbar->container, FALSE, FALSE, 0);

    mw->outer_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    mw->inner_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);

    mw->file_browser = file_browser_pane_create(handle_folder_selected, mw);

    TrackListCallbacks tl_cbs = {
        .on_selected       = handle_track_selected,
        .on_activated      = handle_track_activated,
        .on_convert_track  = handle_convert_track,
        .on_convert_album  = handle_convert_album,
        .on_share_track    = handle_share_track,
        .on_add_to_queue   = handle_add_to_queue,
        .on_play           = handle_play,
        .on_pause          = handle_pause,
        .on_stop           = handle_stop,
        .on_prev           = handle_prev,
        .on_next           = handle_next,
        .on_seek           = handle_seek,
        .on_volume_changed = handle_volume_changed
    };
    mw->track_list = track_list_create(&tl_cbs, mw);
    mw->tag_editor = tag_editor_pane_create(handle_tags_saved, mw);
    mw->cover_pane = cover_pane_create();

    GtkWidget *center_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(center_vbox), mw->track_list->container, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(center_vbox), mw->tag_editor->container, FALSE, FALSE, 0);

    gtk_paned_pack1(GTK_PANED(mw->inner_paned), mw->file_browser->container, FALSE, FALSE);
    gtk_paned_pack2(GTK_PANED(mw->inner_paned), center_vbox, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(mw->inner_paned), 240);

    gtk_paned_pack1(GTK_PANED(mw->outer_paned), mw->inner_paned, TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(mw->outer_paned), mw->cover_pane->container, FALSE, FALSE);
    gtk_paned_set_position(GTK_PANED(mw->outer_paned), 1040);

    gtk_box_pack_start(GTK_BOX(root_vbox), mw->outer_paned, TRUE, TRUE, 0);

    return mw;
}

void main_window_show(MainWindow *mw)
{
    if (mw != NULL && mw->window != NULL) {
        gtk_widget_show_all(mw->window);
    }
}
