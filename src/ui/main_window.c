#include "ui/main_window.h"
#include "ui/converter_dialog.h"
#include "ui/playlist_dialog.h"
#include "ui/preferences_dialog.h"
#include "core/cd_reader.h"
#include "modules/tagger.h"
#include "modules/transcoder.h"
#include <gdk/gdkkeysyms.h>
#include <stdlib.h>
#include <string.h>

#define MAX_HISTORY_ITEMS 200

static gchar *resolve_app_icon_path(void)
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

static void parse_track_num_and_title(const gchar *raw_name, gint *out_num, gchar **out_title)
{
    gchar *clean = g_strdup(raw_name ? raw_name : "");
    g_strstrip(clean);

    const gchar *p = clean;
    while (*p == ' ' || *p == '\t') p++;

    gchar *endptr = NULL;
    glong parsed = strtol(p, &endptr, 10);
    if (endptr != p && parsed > 0 && parsed <= 999) {
        while (*endptr == ' ' || *endptr == '-' || *endptr == '_' || *endptr == '.') {
            endptr++;
        }
        if (*endptr != '\0') {
            *out_num = (gint)parsed;
            *out_title = g_strdup(endptr);
            g_strstrip(*out_title);
            g_free(clean);
            return;
        }
    }

    *out_title = clean;
}

static GPtrArray *build_transcode_items_from_tracks(GPtrArray *tracks)
{
    GPtrArray *items = g_ptr_array_new_with_free_func((GDestroyNotify)transcode_input_item_free);
    if (tracks == NULL) return items;

    for (guint i = 0; i < tracks->len; i++) {
        const TrackInfo *t = g_ptr_array_index(tracks, i);
        if (t == NULL || t->file_path == NULL) continue;
        g_ptr_array_add(items, transcode_input_item_new(
            t->file_path, t->title, t->artist, t->album,
            t->genre, t->track_num, t->year));
    }
    return items;
}

/* --- Persistencia del historial de reproducción --- */
static gchar *get_history_filepath(void)
{
    return g_build_filename(g_get_user_config_dir(), "hifiStudio", "history.m3u", NULL);
}

static void save_history_to_disk(MainWindow *mw)
{
    gchar *path = get_history_filepath();
    gchar *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);

    GString *buf = g_string_new("#EXTM3U\n");
    for (guint i = 0; i < mw->history_paths->len; i++) {
        const gchar *line = (const gchar *)g_ptr_array_index(mw->history_paths, i);
        g_string_append(buf, line);
        g_string_append_c(buf, '\n');
    }
    g_file_set_contents(path, buf->str, (gssize)buf->len, NULL);
    g_string_free(buf, TRUE);
    g_free(path);
}

static void load_history_from_disk(MainWindow *mw)
{
    gchar *path = get_history_filepath();
    gchar *contents = NULL;
    if (g_file_get_contents(path, &contents, NULL, NULL)) {
        gchar **lines = g_strsplit(contents, "\n", -1);
        for (gsize i = 0; lines[i] != NULL; i++) {
            g_strstrip(lines[i]);
            if (lines[i][0] == '\0' || lines[i][0] == '#') continue;
            if (g_file_test(lines[i], G_FILE_TEST_IS_REGULAR)) {
                g_ptr_array_add(mw->history_paths, g_strdup(lines[i]));
            }
        }
        g_strfreev(lines);
        g_free(contents);
    }
    g_free(path);
}

static void record_track_in_history(MainWindow *mw, const gchar *file_path)
{
    if (mw == NULL || file_path == NULL || *file_path == '\0') return;
    if (g_str_has_prefix(file_path, "cdda://")) return;

    if (mw->history_paths->len > 0) {
        const gchar *latest = (const gchar *)g_ptr_array_index(mw->history_paths, 0);
        if (g_strcmp0(latest, file_path) == 0) {
            return;
        }
    }

    g_ptr_array_insert(mw->history_paths, 0, g_strdup(file_path));
    while (mw->history_paths->len > MAX_HISTORY_ITEMS) {
        g_ptr_array_remove_index(mw->history_paths, mw->history_paths->len - 1);
    }
    save_history_to_disk(mw);
}

/* --- Sincronización de navegación (Álbum / CD / Lista / Cola / Historial) --- */
static void sync_nav_index_for_file(MainWindow *mw, const gchar *file_path)
{
    g_mutex_lock(&mw->nav_mutex);
    mw->nav_current_index = -1;
    if (file_path != NULL) {
        for (guint i = 0; i < mw->nav_paths->len; i++) {
            const gchar *p = (const gchar *)g_ptr_array_index(mw->nav_paths, i);
            if (g_strcmp0(p, file_path) == 0) {
                mw->nav_current_index = (gint)i;
                break;
            }
        }
    }
    g_mutex_unlock(&mw->nav_mutex);
}

static gchar *pop_next_track_threadsafe(MainWindow *mw, gboolean is_gapless_hook)
{
    g_mutex_lock(&mw->nav_mutex);

    if (mw->repeat_mode == REPEAT_MODE_TRACK &&
        mw->nav_current_index >= 0 &&
        (guint)mw->nav_current_index < mw->nav_paths->len) {
        const gchar *cur = (const gchar *)g_ptr_array_index(mw->nav_paths, mw->nav_current_index);
        gchar *res = g_strdup(cur);
        g_mutex_unlock(&mw->nav_mutex);
        return res;
    }

    if (mw->queue_paths->len > 0) {
        gchar *queued = g_strdup((const gchar *)g_ptr_array_index(mw->queue_paths, 0));
        g_ptr_array_remove_index(mw->queue_paths, 0);
        if (is_gapless_hook) {
            mw->queue_changed_in_bg = TRUE;
        }
        g_mutex_unlock(&mw->nav_mutex);
        return queued;
    }

    guint len = mw->nav_paths->len;
    if (len == 0) {
        g_mutex_unlock(&mw->nav_mutex);
        return NULL;
    }

    gint next_idx = -1;
    if (mw->shuffle_enabled) {
        if (len == 1) {
            next_idx = (mw->repeat_mode == REPEAT_MODE_ALBUM) ? 0 : -1;
        } else {
            do {
                next_idx = g_random_int_range(0, (gint)len);
            } while (next_idx == mw->nav_current_index);
        }
    } else {
        gint cand = mw->nav_current_index + 1;
        if (cand < (gint)len) {
            next_idx = cand;
        } else if (mw->repeat_mode == REPEAT_MODE_ALBUM) {
            next_idx = 0;
        }
    }

    gchar *result = NULL;
    if (next_idx >= 0 && (guint)next_idx < len) {
        mw->nav_current_index = next_idx;
        result = g_strdup((const gchar *)g_ptr_array_index(mw->nav_paths, next_idx));
    }

    g_mutex_unlock(&mw->nav_mutex);
    return result;
}

static void append_track_file_to_list(MainWindow *mw, const gchar *full_path,
                                      const gchar *fallback_album, gint fallback_num,
                                      gchar **out_detected_album)
{
    gchar *fname = g_path_get_basename(full_path);
    gchar *fmt = detect_audio_format(fname);

    gchar *fallback_title = g_strdup(fname);
    gchar *dot = strrchr(fallback_title, '.');
    if (dot != NULL) *dot = '\0';

    AudioTags tags = {0};
    tagger_read(full_path, &tags);

    if (out_detected_album != NULL && *out_detected_album == NULL && tags.album != NULL) {
        *out_detected_album = g_strdup(tags.album);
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
        .album     = tags.album  ? tags.album  : (fallback_album ? fallback_album : ""),
        .format    = fmt ? fmt : "AUDIO",
        .track_num = (tags.track_num > 0) ? tags.track_num : fallback_num,
        .genre     = tags.genre  ? tags.genre  : "",
        .year      = tags.year,
        .duration  = dur_buf,
        .file_path = (gchar *)full_path
    };
    track_list_add_track(mw->track_list, &info);

    g_mutex_lock(&mw->nav_mutex);
    g_ptr_array_add(mw->nav_paths, g_strdup(full_path));
    g_mutex_unlock(&mw->nav_mutex);

    audio_tags_clear(&tags);
    g_free(fallback_title);
    g_free(fmt);
    g_free(fname);
}

static void reset_nav_paths(MainWindow *mw)
{
    g_mutex_lock(&mw->nav_mutex);
    g_ptr_array_set_size(mw->nav_paths, 0);
    mw->nav_current_index = -1;
    g_mutex_unlock(&mw->nav_mutex);
}

static void load_queue_into_view(MainWindow *mw);

static void notify_now_playing_ui_and_mpris(MainWindow *mw, const gchar *file_path)
{
    const gchar *cover_path = cover_pane_get_current_cover_path(mw->cover_pane);

    if (g_str_has_prefix(file_path, "cdda://")) {
        TrackInfo *sel = track_list_get_selected(mw->track_list);
        const gchar *t_title  = (sel && sel->title)  ? sel->title  : file_path;
        const gchar *t_artist = (sel && sel->artist) ? sel->artist : "CD de Audio";
        const gchar *t_album  = (sel && sel->album)  ? sel->album  : "CD de Audio";

        gchar *status = g_strdup_printf("Reproduciendo CD:\n%s", t_title);
        cover_pane_set_now_playing(mw->cover_pane, status);
        g_free(status);

        mpris_service_update_metadata(mw->mpris_service, t_title, t_artist, t_album, 0, cover_path);
        mpris_service_update_playback_status(mw->mpris_service, "Playing");
        track_info_free(sel);
    } else {
        AudioTags tags = {0};
        tagger_read(file_path, &tags);
        gchar *fallback = g_path_get_basename(file_path);
        const gchar *t_title  = tags.title  ? tags.title  : fallback;
        const gchar *t_artist = tags.artist ? tags.artist : "Artista desconocido";
        const gchar *t_album  = tags.album  ? tags.album  : mw->cover_pane->current_album_name;

        gchar *status = g_strdup_printf("Reproduciendo:\n%s", t_title);
        cover_pane_set_now_playing(mw->cover_pane, status);
        g_free(status);

        mpris_service_update_metadata(mw->mpris_service, t_title, t_artist, t_album,
                                      tags.duration_sec, cover_path);
        mpris_service_update_playback_status(mw->mpris_service, "Playing");

        g_free(fallback);
        audio_tags_clear(&tags);
    }
}

static void start_playing_path(MainWindow *mw, const gchar *file_path)
{
    if (mw == NULL || file_path == NULL || *file_path == '\0') return;

    if (audio_engine_play_file(mw->audio_engine, file_path)) {
        sync_nav_index_for_file(mw, file_path);
        record_track_in_history(mw, file_path);
        track_list_select_by_path(mw->track_list, file_path);
        notify_now_playing_ui_and_mpris(mw, file_path);

        if (mw->track_list->view_mode == TRACK_VIEW_QUEUE) {
            load_queue_into_view(mw);
        }
    }
}

static void load_audio_folder(MainWindow *mw, const gchar *dir_path)
{
    if (dir_path == NULL) return;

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
    reset_nav_paths(mw);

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
        append_track_file_to_list(mw, full, folder_name, fallback_num++, &detected_album);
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

static void handle_read_cd(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;

    cover_pane_set_now_playing(mw->cover_pane, "Leyendo CD de Audio...");
    while (gtk_events_pending()) {
        gtk_main_iteration();
    }

    GError *err = NULL;
    GPtrArray *cd_tracks = cd_reader_scan(NULL, &err);
    if (cd_tracks == NULL) {
        cover_pane_set_now_playing(mw->cover_pane, "Ningún archivo en reproducción.");
        GtkWidget *dlg = gtk_message_dialog_new(
            GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "Lectura de CD de Audio:\n%s",
            err ? err->message : "No se encontró un CD de audio.");
        gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
        g_clear_error(&err);
        return;
    }

    if (mw->track_list->view_mode != TRACK_VIEW_COLLECTION) {
        track_list_set_view_mode(mw->track_list, TRACK_VIEW_COLLECTION);
    }

    reset_nav_paths(mw);
    track_list_begin_album(mw->track_list, "CD de Audio", "");

    for (guint i = 0; i < cd_tracks->len; i++) {
        const CdTrackEntry *item = g_ptr_array_index(cd_tracks, i);
        gchar dur_buf[16];
        if (item->duration_sec > 0) {
            g_snprintf(dur_buf, sizeof(dur_buf), "%d:%02d",
                       item->duration_sec / 60, item->duration_sec % 60);
        } else {
            g_strlcpy(dur_buf, "0:00", sizeof(dur_buf));
        }

        TrackInfo info = {
            .title     = item->title,
            .artist    = "Artista desconocido",
            .album     = "CD de Audio",
            .format    = "CDDA",
            .track_num = item->track_num,
            .genre     = "",
            .year      = 0,
            .duration  = dur_buf,
            .file_path = item->uri
        };
        track_list_add_track(mw->track_list, &info);

        g_mutex_lock(&mw->nav_mutex);
        g_ptr_array_add(mw->nav_paths, g_strdup(item->uri));
        g_mutex_unlock(&mw->nav_mutex);
    }

    cover_pane_load_for_folder(mw->cover_pane, NULL, "CD de Audio", (gint)cd_tracks->len);
    cover_pane_set_now_playing(mw->cover_pane, "CD de Audio cargado.");
    g_ptr_array_unref(cd_tracks);
}

static void load_playlist_into_view(MainWindow *mw, const gchar *playlist_name)
{
    reset_nav_paths(mw);

    if (playlist_name == NULL || *playlist_name == '\0') {
        track_list_show_welcome(mw->track_list);
        cover_pane_load_for_folder(mw->cover_pane, NULL, "Sin listas creadas", 0);
        return;
    }

    GPtrArray *paths = playlist_manager_get_tracks(mw->playlist_manager, playlist_name);
    if (paths->len == 0) {
        track_list_show_welcome(mw->track_list);
        cover_pane_load_for_folder(mw->cover_pane, NULL, playlist_name, 0);
        g_ptr_array_unref(paths);
        return;
    }

    track_list_begin_album(mw->track_list, playlist_name, "");

    gint count = 0;
    gchar *first_dir = NULL;
    for (guint i = 0; i < paths->len; i++) {
        const gchar *fpath = (const gchar *)g_ptr_array_index(paths, i);
        if (!g_file_test(fpath, G_FILE_TEST_IS_REGULAR)) continue;

        if (first_dir == NULL) {
            first_dir = g_path_get_dirname(fpath);
        }
        append_track_file_to_list(mw, fpath, playlist_name, ++count, NULL);
    }

    if (count == 0) {
        track_list_show_welcome(mw->track_list);
    }
    cover_pane_load_for_folder(mw->cover_pane, first_dir, playlist_name, count);

    g_free(first_dir);
    g_ptr_array_unref(paths);
}

static void load_queue_into_view(MainWindow *mw)
{
    reset_nav_paths(mw);

    g_mutex_lock(&mw->nav_mutex);
    guint count = mw->queue_paths->len;
    GPtrArray *copy = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < count; i++) {
        g_ptr_array_add(copy, g_strdup((const gchar *)g_ptr_array_index(mw->queue_paths, i)));
    }
    g_mutex_unlock(&mw->nav_mutex);

    if (copy->len == 0) {
        track_list_set_aux_status(mw->track_list, "La cola de reproducción está vacía.", FALSE);
        track_list_show_welcome(mw->track_list);
        cover_pane_load_for_folder(mw->cover_pane, NULL, "Cola de reproducción", 0);
        g_ptr_array_unref(copy);
        return;
    }

    gchar *status = g_strdup_printf("%u pista%s en espera",
                                    copy->len, copy->len == 1 ? "" : "s");
    track_list_set_aux_status(mw->track_list, status, TRUE);
    g_free(status);

    track_list_begin_album(mw->track_list, "Cola de reproducción", "");
    for (guint i = 0; i < copy->len; i++) {
        const gchar *fpath = (const gchar *)g_ptr_array_index(copy, i);
        append_track_file_to_list(mw, fpath, "Cola", (gint)i + 1, NULL);
    }
    cover_pane_load_for_folder(mw->cover_pane, NULL, "Cola de reproducción", (gint)copy->len);
    g_ptr_array_unref(copy);
}

static void load_history_into_view(MainWindow *mw)
{
    reset_nav_paths(mw);

    if (mw->history_paths->len == 0) {
        track_list_set_aux_status(mw->track_list, "Aún no hay pistas en el historial.", FALSE);
        track_list_show_welcome(mw->track_list);
        cover_pane_load_for_folder(mw->cover_pane, NULL, "Historial", 0);
        return;
    }

    gchar *status = g_strdup_printf("%u pista%s reproducida%s recientemente",
                                    mw->history_paths->len,
                                    mw->history_paths->len == 1 ? "" : "s",
                                    mw->history_paths->len == 1 ? "" : "s");
    track_list_set_aux_status(mw->track_list, status, TRUE);
    g_free(status);

    track_list_begin_album(mw->track_list, "Historial", "");
    gint count = 0;
    for (guint i = 0; i < mw->history_paths->len; i++) {
        const gchar *fpath = (const gchar *)g_ptr_array_index(mw->history_paths, i);
        if (!g_file_test(fpath, G_FILE_TEST_IS_REGULAR)) continue;
        append_track_file_to_list(mw, fpath, "Historial", ++count, NULL);
    }
    cover_pane_load_for_folder(mw->cover_pane, NULL, "Historial", count);
}

static void refresh_playlists_ui(MainWindow *mw, const gchar *select_name)
{
    GPtrArray *names = playlist_manager_get_names(mw->playlist_manager);
    track_list_set_playlists(mw->track_list, names, select_name);
    g_ptr_array_unref(names);

    if (mw->track_list->view_mode == TRACK_VIEW_PLAYLISTS) {
        gchar *active = track_list_get_selected_playlist(mw->track_list);
        load_playlist_into_view(mw, active);
        g_free(active);
    }
}

/* --- Drag & Drop desde el gestor de archivos del escritorio --- */
static void on_window_drag_data_received(GtkWidget *widget, GdkDragContext *context,
                                         gint x, gint y, GtkSelectionData *data,
                                         guint info, guint time, gpointer user_data)
{
    (void)widget; (void)x; (void)y; (void)info;
    MainWindow *mw = (MainWindow *)user_data;

    gchar **uris = gtk_selection_data_get_uris(data);
    if (uris == NULL) {
        gtk_drag_finish(context, FALSE, FALSE, time);
        return;
    }

    gboolean opened_folder = FALSE;
    guint enqueued_count = 0;

    for (gsize i = 0; uris[i] != NULL; i++) {
        gchar *local_path = g_filename_from_uri(uris[i], NULL, NULL);
        if (local_path == NULL) continue;

        if (!opened_folder && g_file_test(local_path, G_FILE_TEST_IS_DIR)) {
            file_browser_pane_open_dir(mw->file_browser, local_path);
            track_list_set_view_mode(mw->track_list, TRACK_VIEW_COLLECTION);
            load_audio_folder(mw, local_path);
            opened_folder = TRUE;
        } else if (g_file_test(local_path, G_FILE_TEST_IS_REGULAR)) {
            gchar *fmt = detect_audio_format(local_path);
            if (fmt != NULL) {
                g_mutex_lock(&mw->nav_mutex);
                g_ptr_array_add(mw->queue_paths, g_strdup(local_path));
                g_mutex_unlock(&mw->nav_mutex);
                enqueued_count++;
                g_free(fmt);
            }
        }
        g_free(local_path);
    }

    g_strfreev(uris);

    if (enqueued_count > 0) {
        gchar *msg = g_strdup_printf("%u pista%s añadida%s a la cola",
                                     enqueued_count,
                                     enqueued_count == 1 ? "" : "s",
                                     enqueued_count == 1 ? "" : "s");
        cover_pane_set_now_playing(mw->cover_pane, msg);
        g_free(msg);

        if (!opened_folder) {
            track_list_set_view_mode(mw->track_list, TRACK_VIEW_QUEUE);
            load_queue_into_view(mw);
        }
    }

    gtk_drag_finish(context, (opened_folder || enqueued_count > 0), FALSE, time);
}

/* --- Callbacks del motor de audio --- */
static void handle_audio_progress(gdouble pos_sec, gdouble dur_sec, gpointer user_data)
{
    track_list_set_progress(((MainWindow *)user_data)->track_list, pos_sec, dur_sec);
}

static void handle_audio_spectrum(const gdouble *levels, gint num_bands, gpointer user_data)
{
    cover_pane_update_spectrum(((MainWindow *)user_data)->cover_pane, levels, num_bands);
}

static void handle_audio_vu_level(gdouble left_norm, gdouble right_norm, gpointer user_data)
{
    cover_pane_update_vu(((MainWindow *)user_data)->cover_pane, left_norm, right_norm);
}

static gchar *handle_audio_about_to_finish(gpointer user_data)
{
    return pop_next_track_threadsafe((MainWindow *)user_data, TRUE);
}

static void handle_audio_gapless_started(const gchar *new_file_path, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (new_file_path == NULL) return;

    record_track_in_history(mw, new_file_path);
    track_list_select_by_path(mw->track_list, new_file_path);
    notify_now_playing_ui_and_mpris(mw, new_file_path);

    g_mutex_lock(&mw->nav_mutex);
    gboolean q_dirty = mw->queue_changed_in_bg;
    mw->queue_changed_in_bg = FALSE;
    g_mutex_unlock(&mw->nav_mutex);

    if (q_dirty && mw->track_list->view_mode == TRACK_VIEW_QUEUE) {
        load_queue_into_view(mw);
    } else if (mw->track_list->view_mode == TRACK_VIEW_HISTORY) {
        load_history_into_view(mw);
    }
}

static void handle_audio_eos(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *next_path = pop_next_track_threadsafe(mw, FALSE);
    if (next_path != NULL) {
        start_playing_path(mw, next_path);
        g_free(next_path);
    } else {
        track_list_set_progress(mw->track_list, 0.0, 0.0);
        cover_pane_set_now_playing(mw->cover_pane, "Ningún archivo en reproducción.");
        cover_pane_reset_meters(mw->cover_pane);
        mpris_service_update_playback_status(mw->mpris_service, "Stopped");
    }
}

static void handle_audio_error(const gchar *message, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *txt = g_strdup_printf("Error de audio:\n%s", message ? message : "Desconocido");
    cover_pane_set_now_playing(mw->cover_pane, txt);
    cover_pane_reset_meters(mw->cover_pane);
    mpris_service_update_playback_status(mw->mpris_service, "Stopped");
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
        mpris_service_update_playback_status(mw->mpris_service, "Playing");
        g_free(status);
    } else {
        start_playing_path(mw, sel->file_path);
    }

    track_info_free(sel);
}

static void handle_pause(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PLAYING) {
        audio_engine_pause(mw->audio_engine);
        cover_pane_set_now_playing(mw->cover_pane, "En pausa.");
        cover_pane_reset_meters(mw->cover_pane);
        mpris_service_update_playback_status(mw->mpris_service, "Paused");
    } else if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PAUSED) {
        handle_play(user_data);
    }
}

static void handle_play_pause_toggle(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (audio_engine_get_state(mw->audio_engine) == AUDIO_STATE_PLAYING) {
        handle_pause(user_data);
    } else {
        handle_play(user_data);
    }
}

static void handle_stop(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    audio_engine_stop(mw->audio_engine);
    cover_pane_set_now_playing(mw->cover_pane, "Ningún archivo en reproducción.");
    cover_pane_reset_meters(mw->cover_pane);
    mpris_service_update_playback_status(mw->mpris_service, "Stopped");
}

static void handle_prev(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *prev = track_list_select_relative(mw->track_list, -1);
    if (prev != NULL) {
        start_playing_path(mw, prev->file_path);
        track_info_free(prev);
    }
}

static void handle_next(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *next_path = pop_next_track_threadsafe(mw, FALSE);
    if (next_path != NULL) {
        start_playing_path(mw, next_path);
        g_free(next_path);
    }
}

static void handle_shuffle_toggled(gboolean enabled, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    g_mutex_lock(&mw->nav_mutex);
    mw->shuffle_enabled = enabled;
    g_mutex_unlock(&mw->nav_mutex);
}

static void handle_repeat_changed(RepeatMode mode, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    g_mutex_lock(&mw->nav_mutex);
    mw->repeat_mode = mode;
    g_mutex_unlock(&mw->nav_mutex);
}

static void handle_seek(gdouble seconds, gpointer user_data)
{
    audio_engine_seek(((MainWindow *)user_data)->audio_engine, seconds);
}

static void handle_volume_changed(gdouble volume, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    audio_engine_set_volume(mw->audio_engine, volume);
    mpris_service_update_volume(mw->mpris_service, volume);
}

/* --- Callbacks MPRIS2 --- */
static void handle_mpris_raise(gpointer user_data)
{
    gtk_window_present(GTK_WINDOW(((MainWindow *)user_data)->window));
}

static void handle_mpris_seek_offset(gdouble offset_sec, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gdouble cur = audio_engine_get_position(mw->audio_engine);
    audio_engine_seek(mw->audio_engine, MAX(0.0, cur + offset_sec));
}

static void handle_mpris_set_volume(gdouble volume, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    audio_engine_set_volume(mw->audio_engine, volume);
    gtk_scale_button_set_value(GTK_SCALE_BUTTON(mw->track_list->volume_button), volume);
}

static gdouble handle_mpris_get_position(gpointer user_data)
{
    return audio_engine_get_position(((MainWindow *)user_data)->audio_engine);
}

/* --- Callbacks de listas, cola, historial y menús --- */
static void handle_new_playlist(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gchar *created = playlist_dialog_show_create(GTK_WINDOW(mw->window), mw->playlist_manager);
    if (created != NULL) {
        refresh_playlists_ui(mw, created);
        gchar *msg = g_strdup_printf("Lista creada:\n%s", created);
        cover_pane_set_now_playing(mw->cover_pane, msg);
        g_free(msg);
        g_free(created);
    }
}

static void handle_add_to_playlist(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (info == NULL || info->file_path == NULL) return;

    if (g_str_has_prefix(info->file_path, "cdda://")) {
        GtkWidget *dlg = gtk_message_dialog_new(
            GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "Las pistas de un CD de audio deben extraerse primero al disco con 'Convertir' antes de añadirlas a una lista permanente.");
        gtk_dialog_run(GTK_DIALOG(dlg));
        gtk_widget_destroy(dlg);
        return;
    }

    gchar *target_list = playlist_dialog_show_add_track(
        GTK_WINDOW(mw->window), mw->playlist_manager, info->title, info->file_path);

    if (target_list != NULL) {
        refresh_playlists_ui(mw, target_list);
        gchar *msg = g_strdup_printf("Añadida a '%s':\n%s",
                                     target_list, info->title ? info->title : "");
        cover_pane_set_now_playing(mw->cover_pane, msg);
        g_free(msg);
        g_free(target_list);
    }
}

static void handle_enqueue_track(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (info == NULL || info->file_path == NULL) return;

    g_mutex_lock(&mw->nav_mutex);
    g_ptr_array_add(mw->queue_paths, g_strdup(info->file_path));
    guint total = mw->queue_paths->len;
    g_mutex_unlock(&mw->nav_mutex);

    gchar *msg = g_strdup_printf("Encolada (%u en espera):\n%s",
                                 total, info->title ? info->title : "");
    cover_pane_set_now_playing(mw->cover_pane, msg);
    g_free(msg);
}

static void handle_remove_row(gint row_index, const TrackInfo *info, gpointer user_data)
{
    (void)info;
    MainWindow *mw = (MainWindow *)user_data;

    if (mw->track_list->view_mode == TRACK_VIEW_PLAYLISTS) {
        gchar *active_list = track_list_get_selected_playlist(mw->track_list);
        if (active_list != NULL) {
            if (playlist_manager_remove_track_at(mw->playlist_manager, active_list, row_index, NULL)) {
                load_playlist_into_view(mw, active_list);
            }
            g_free(active_list);
        }
    } else if (mw->track_list->view_mode == TRACK_VIEW_QUEUE) {
        g_mutex_lock(&mw->nav_mutex);
        if (row_index >= 0 && (guint)row_index < mw->queue_paths->len) {
            g_ptr_array_remove_index(mw->queue_paths, (guint)row_index);
        }
        g_mutex_unlock(&mw->nav_mutex);
        load_queue_into_view(mw);
    }
}

static void handle_clear_active_list(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;

    if (mw->track_list->view_mode == TRACK_VIEW_QUEUE) {
        g_mutex_lock(&mw->nav_mutex);
        g_ptr_array_set_size(mw->queue_paths, 0);
        g_mutex_unlock(&mw->nav_mutex);
        load_queue_into_view(mw);
    } else if (mw->track_list->view_mode == TRACK_VIEW_HISTORY) {
        g_ptr_array_set_size(mw->history_paths, 0);
        save_history_to_disk(mw);
        load_history_into_view(mw);
    }
}

static void handle_playlist_selected(const gchar *playlist_name, gpointer user_data)
{
    load_playlist_into_view((MainWindow *)user_data, playlist_name);
}

static void handle_delete_playlist(const gchar *playlist_name, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (playlist_name == NULL) return;

    GtkWidget *confirm = gtk_message_dialog_new(
        GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "¿Deseas eliminar la lista de reproducción '%s'?", playlist_name);

    if (gtk_dialog_run(GTK_DIALOG(confirm)) == GTK_RESPONSE_YES) {
        playlist_manager_delete_list(mw->playlist_manager, playlist_name, NULL);
        refresh_playlists_ui(mw, NULL);
    }
    gtk_widget_destroy(confirm);
}

static void handle_view_mode_changed(TrackViewMode mode, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    switch (mode) {
        case TRACK_VIEW_PLAYLISTS:
            refresh_playlists_ui(mw, NULL);
            break;
        case TRACK_VIEW_QUEUE:
            load_queue_into_view(mw);
            break;
        case TRACK_VIEW_HISTORY:
            load_history_into_view(mw);
            break;
        case TRACK_VIEW_COLLECTION:
        default:
            load_audio_folder(mw, mw->file_browser->current_dir);
            break;
    }
}

static void handle_folder_selected(const gchar *dir_path, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (mw->track_list->view_mode != TRACK_VIEW_COLLECTION) {
        track_list_set_view_mode(mw->track_list, TRACK_VIEW_COLLECTION);
    }
    load_audio_folder(mw, dir_path);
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
            track_list_set_view_mode(mw->track_list, TRACK_VIEW_COLLECTION);
            load_audio_folder(mw, folder);
            g_free(folder);
        }
    }
    gtk_widget_destroy(dialog);
}

static void handle_edit_cut(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(mw->window));
    if (GTK_IS_EDITABLE(focus)) {
        gtk_editable_cut_clipboard(GTK_EDITABLE(focus));
    }
}

static void handle_edit_copy(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(mw->window));
    if (GTK_IS_EDITABLE(focus)) {
        gtk_editable_copy_clipboard(GTK_EDITABLE(focus));
    }
}

static void handle_edit_paste(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(mw->window));
    if (GTK_IS_EDITABLE(focus)) {
        gtk_editable_paste_clipboard(GTK_EDITABLE(focus));
    }
}

static void handle_restore_view(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    gtk_paned_set_position(GTK_PANED(mw->inner_paned), 240);
    gtk_paned_set_position(GTK_PANED(mw->outer_paned), 1040);
    gtk_toggle_tool_button_set_active(
        GTK_TOGGLE_TOOL_BUTTON(mw->menu_toolbar->toggle_search_btn), TRUE);
}

static void handle_open_preferences(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (preferences_dialog_show(GTK_WINDOW(mw->window), mw->settings)) {
        audio_engine_set_gapless(mw->audio_engine, mw->settings->gapless_enabled);
    }
}

static void handle_open_help(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(mw->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO,
        GTK_BUTTONS_CLOSE,
        "Guía rápida de HI-FI Studio");

    gtk_message_dialog_format_secondary_markup(
        GTK_MESSAGE_DIALOG(dlg),
        "<b>Navegación y carga:</b>\n"
        "• Explora carpetas, pendrives USB o pulsa <i>Leer CD de Audio</i> en el panel izquierdo.\n"
        "• También puedes arrastrar una carpeta o archivos de audio directamente sobre la ventana.\n\n"
        "<b>Conversión y etiquetas:</b>\n"
        "• Pulsa <i>Convertir</i> en una pista o <i>Convertir todo el álbum</i> para exportar a FLAC, MP3, OGG o WAV conservando etiquetas.\n"
        "• Activa <i>Mostrar el editor de etiquetas</i> para editar pistas individuales o aplicar metadatos en lote.\n\n"
        "<b>Atajos de teclado:</b>\n"
        "• <b>Espacio:</b> Reproducir / Pausar\n"
        "• <b>Ctrl + F:</b> Buscar pista\n"
        "• <b>Ctrl + E:</b> Mostrar / ocultar editor de etiquetas\n"
        "• <b>Ctrl + Flecha Izquierda / Derecha:</b> Pista anterior / siguiente\n"
        "• <b>Ctrl + Q:</b> Salir");

    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void handle_open_about(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    const gchar *authors[] = { "HI-FI Studio Team", NULL };

    GdkPixbuf *logo_pix = NULL;
    gchar *icon_path = resolve_app_icon_path();
    if (icon_path != NULL) {
        logo_pix = gdk_pixbuf_new_from_file_at_scale(icon_path, 96, 96, TRUE, NULL);
        g_free(icon_path);
    }

    if (logo_pix != NULL) {
        gtk_show_about_dialog(
            GTK_WINDOW(mw->window),
            "program-name", "HI-FI Studio",
            "version", "0.1.0",
            "comments", "Reproductor de audio, extractor/conversor (MP3, OGG, FLAC, WAV), analizador de espectro, vúmetro estéreo y editor de etiquetas para GNU/Linux.",
            "logo", logo_pix,
            "license-type", GTK_LICENSE_GPL_3_0,
            "authors", authors,
            NULL);
        g_object_unref(logo_pix);
    } else {
        gtk_show_about_dialog(
            GTK_WINDOW(mw->window),
            "program-name", "HI-FI Studio",
            "version", "0.1.0",
            "comments", "Reproductor de audio, extractor/conversor (MP3, OGG, FLAC, WAV), analizador de espectro, vúmetro estéreo y editor de etiquetas para GNU/Linux.",
            "logo-icon-name", "multimedia-audio-player",
            "license-type", GTK_LICENSE_GPL_3_0,
            "authors", authors,
            NULL);
    }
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

static void handle_convert_album(const gchar *album_name, const gchar *album_dir, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GPtrArray *tracks = track_list_get_all_tracks(mw->track_list);

    gboolean is_cd_or_virtual = (album_dir == NULL || *album_dir == '\0');
    GPtrArray *items = is_cd_or_virtual ? build_transcode_items_from_tracks(tracks) : NULL;

    converter_dialog_show(GTK_WINDOW(mw->window),
                          album_name,
                          album_dir,
                          items,
                          TRUE,
                          mw->settings);

    if (items != NULL) g_ptr_array_unref(items);
    g_ptr_array_unref(tracks);
}

static void handle_open_converter_menu(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    handle_convert_album(mw->track_list->current_album_name,
                         mw->track_list->current_album_dir,
                         mw);
}

static void handle_open_equalizer(gpointer user_data)
{
    equalizer_dialog_show(((MainWindow *)user_data)->equalizer_dialog);
}

static void handle_track_selected(const TrackInfo *info, gpointer user_data)
{
    tag_editor_pane_load_track(((MainWindow *)user_data)->tag_editor, info);
}

static void handle_track_activated(const TrackInfo *info, gpointer user_data)
{
    if (info != NULL) {
        start_playing_path((MainWindow *)user_data, info->file_path);
    }
}

static void handle_convert_track(const TrackInfo *info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    if (info == NULL) return;

    GPtrArray *items = NULL;
    if (info->file_path != NULL && g_str_has_prefix(info->file_path, "cdda://")) {
        items = g_ptr_array_new_with_free_func((GDestroyNotify)transcode_input_item_free);
        g_ptr_array_add(items, transcode_input_item_new(
            info->file_path, info->title, info->artist, info->album,
            info->genre, info->track_num, info->year));
    }

    converter_dialog_show(GTK_WINDOW(mw->window), info->title, info->file_path,
                          items, FALSE, mw->settings);

    if (items != NULL) g_ptr_array_unref(items);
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
        "Ubicación de '%s' copiada al portapapeles para compartir:\n%s",
        info->title ? info->title : "",
        info->file_path ? info->file_path : "");
    gtk_dialog_run(GTK_DIALOG(msg));
    gtk_widget_destroy(msg);
}

static void handle_tags_saved(const TrackInfo *updated_info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    TrackInfo *sel = track_list_get_selected(mw->track_list);
    if (sel == NULL) return;

    if (sel->file_path != NULL && g_str_has_prefix(sel->file_path, "cdda://")) {
        track_list_update_selected(mw->track_list, updated_info);
        gchar *cd_msg = g_strdup_printf("Etiquetas preparadas para extraer:\n%s",
                                        updated_info->title ? updated_info->title : "");
        cover_pane_set_now_playing(mw->cover_pane, cd_msg);
        g_free(cd_msg);
        track_info_free(sel);
        return;
    }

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

    track_info_free(sel);
}

static void handle_apply_album_tags(const TrackInfo *updated_info, gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GPtrArray *tracks = track_list_get_all_tracks(mw->track_list);
    if (tracks->len == 0) {
        g_ptr_array_unref(tracks);
        return;
    }

    gint saved_files = 0;
    gint local_files = 0;

    for (guint i = 0; i < tracks->len; i++) {
        TrackInfo *t = g_ptr_array_index(tracks, i);
        g_free(t->artist); t->artist = g_strdup(updated_info->artist ? updated_info->artist : "");
        g_free(t->album);  t->album  = g_strdup(updated_info->album  ? updated_info->album  : "");
        g_free(t->genre);  t->genre  = g_strdup(updated_info->genre  ? updated_info->genre  : "");
        t->year = updated_info->year;

        if (t->file_path != NULL && !g_str_has_prefix(t->file_path, "cdda://")) {
            local_files++;
            AudioTags tags = {
                .title     = t->title,
                .artist    = t->artist,
                .album     = t->album,
                .genre     = t->genre,
                .track_num = t->track_num,
                .year      = t->year
            };
            if (tagger_write(t->file_path, &tags, NULL)) {
                saved_files++;
            }
        }
    }

    track_list_update_all_tracks(mw->track_list, tracks);
    if (updated_info->album != NULL && *updated_info->album != '\0') {
        cover_pane_load_for_folder(mw->cover_pane, mw->cover_pane->current_dir_path,
                                   updated_info->album, (gint)tracks->len);
    }

    gchar *msg = (local_files > 0)
        ? g_strdup_printf("Etiquetas de álbum aplicadas\n(%d/%d archivos guardados)",
                          saved_files, local_files)
        : g_strdup_printf("Etiquetas de álbum preparadas\n(%u pistas de CD)", tracks->len);
    cover_pane_set_now_playing(mw->cover_pane, msg);
    g_free(msg);

    g_ptr_array_unref(tracks);
}

static void handle_autofill_tags(gpointer user_data)
{
    MainWindow *mw = (MainWindow *)user_data;
    GPtrArray *tracks = track_list_get_all_tracks(mw->track_list);
    if (tracks->len == 0) {
        g_ptr_array_unref(tracks);
        return;
    }

    gint local_files = 0;
    for (guint i = 0; i < tracks->len; i++) {
        TrackInfo *t = g_ptr_array_index(tracks, i);
        gchar *raw_source = NULL;

        if (t->file_path != NULL && !g_str_has_prefix(t->file_path, "cdda://")) {
            local_files++;
            raw_source = g_path_get_basename(t->file_path);
            gchar *dot = strrchr(raw_source, '.');
            if (dot != NULL) *dot = '\0';
        } else {
            raw_source = g_strdup(t->title);
        }

        gint num = (t->track_num > 0) ? t->track_num : (gint)(i + 1);
        gchar *clean_title = NULL;
        parse_track_num_and_title(raw_source, &num, &clean_title);

        t->track_num = num;
        g_free(t->title);
        t->title = clean_title;
        g_free(raw_source);
    }

    track_list_update_all_tracks(mw->track_list, tracks);

    TrackInfo *sel = track_list_get_selected(mw->track_list);
    if (sel != NULL) {
        tag_editor_pane_load_track(mw->tag_editor, sel);
        track_info_free(sel);
    }

    if (local_files > 0) {
        GtkWidget *ask = gtk_message_dialog_new(
            GTK_WINDOW(mw->window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
            "Se detectaron los números de pista y títulos en %u pistas.\n"
            "¿Deseas guardar estos cambios directamente en los archivos de audio?",
            tracks->len);

        if (gtk_dialog_run(GTK_DIALOG(ask)) == GTK_RESPONSE_YES) {
            gint saved = 0;
            for (guint i = 0; i < tracks->len; i++) {
                const TrackInfo *t = g_ptr_array_index(tracks, i);
                if (t->file_path == NULL || g_str_has_prefix(t->file_path, "cdda://")) continue;

                AudioTags tags = {
                    .title     = t->title,
                    .artist    = t->artist,
                    .album     = t->album,
                    .genre     = t->genre,
                    .track_num = t->track_num,
                    .year      = t->year
                };
                if (tagger_write(t->file_path, &tags, NULL)) {
                    saved++;
                }
            }
            gchar *ok_msg = g_strdup_printf("Auto-completado guardado:\n%d/%d archivos",
                                            saved, local_files);
            cover_pane_set_now_playing(mw->cover_pane, ok_msg);
            g_free(ok_msg);
        }
        gtk_widget_destroy(ask);
    }

    g_ptr_array_unref(tracks);
}

static gboolean on_window_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data)
{
    (void)widget;
    MainWindow *mw = (MainWindow *)user_data;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(mw->window));
    gboolean typing_in_entry = (focus != NULL && GTK_IS_ENTRY(focus));

    if (event->keyval == GDK_KEY_F1) {
        handle_open_help(mw);
        return TRUE;
    }

    if (event->keyval == GDK_KEY_space && !typing_in_entry) {
        handle_play_pause_toggle(mw);
        return TRUE;
    }

    if ((event->state & GDK_CONTROL_MASK) != 0) {
        switch (event->keyval) {
            case GDK_KEY_f:
            case GDK_KEY_F:
                gtk_toggle_tool_button_set_active(
                    GTK_TOGGLE_TOOL_BUTTON(mw->menu_toolbar->toggle_search_btn), TRUE);
                gtk_widget_grab_focus(mw->track_list->search_entry);
                return TRUE;

            case GDK_KEY_e:
            case GDK_KEY_E: {
                GtkToggleToolButton *btn = GTK_TOGGLE_TOOL_BUTTON(
                    mw->menu_toolbar->toggle_tag_editor_btn);
                gtk_toggle_tool_button_set_active(btn, !gtk_toggle_tool_button_get_active(btn));
                return TRUE;
            }

            case GDK_KEY_q:
            case GDK_KEY_Q:
                handle_quit(mw);
                return TRUE;

            case GDK_KEY_Right:
                handle_next(mw);
                return TRUE;

            case GDK_KEY_Left:
                handle_prev(mw);
                return TRUE;

            default:
                break;
        }
    }

    return FALSE;
}

static void on_window_destroy(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    MainWindow *mw = (MainWindow *)user_data;
    mpris_service_free(mw->mpris_service);
    equalizer_dialog_free(mw->equalizer_dialog);
    audio_engine_free(mw->audio_engine);
    playlist_manager_free(mw->playlist_manager);
    menu_toolbar_free(mw->menu_toolbar);
    file_browser_pane_free(mw->file_browser);
    track_list_free(mw->track_list);
    tag_editor_pane_free(mw->tag_editor);
    cover_pane_free(mw->cover_pane);
    app_settings_free(mw->settings);

    g_ptr_array_unref(mw->nav_paths);
    g_ptr_array_unref(mw->queue_paths);
    g_ptr_array_unref(mw->history_paths);
    g_mutex_clear(&mw->nav_mutex);
    g_free(mw);
}

MainWindow *main_window_create(GtkApplication *app)
{
    MainWindow *mw = g_new0(MainWindow, 1);
    g_mutex_init(&mw->nav_mutex);
    mw->nav_paths         = g_ptr_array_new_with_free_func(g_free);
    mw->nav_current_index = -1;
    mw->queue_paths       = g_ptr_array_new_with_free_func(g_free);
    mw->history_paths     = g_ptr_array_new_with_free_func(g_free);

    mw->settings = app_settings_load();
    load_history_from_disk(mw);

    mw->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(mw->window), "HI-FI Studio");
    gtk_window_set_default_size(GTK_WINDOW(mw->window), 1320, 760);

    gchar *icon_path = resolve_app_icon_path();
    if (icon_path != NULL) {
        gtk_window_set_icon_from_file(GTK_WINDOW(mw->window), icon_path, NULL);
        g_free(icon_path);
    } else {
        gtk_window_set_icon_name(GTK_WINDOW(mw->window), "multimedia-audio-player");
    }

    static const GtkTargetEntry dnd_targets[] = {
        { (gchar *)"text/uri-list", 0, 0 }
    };
    gtk_drag_dest_set(mw->window, GTK_DEST_DEFAULT_ALL, dnd_targets, 1, GDK_ACTION_COPY);
    g_signal_connect(mw->window, "drag-data-received",
                     G_CALLBACK(on_window_drag_data_received), mw);

    g_signal_connect(mw->window, "key-press-event", G_CALLBACK(on_window_key_press), mw);
    g_signal_connect(mw->window, "destroy", G_CALLBACK(on_window_destroy), mw);

    AudioEngineCallbacks ae_cbs = {
        .on_progress        = handle_audio_progress,
        .on_spectrum        = handle_audio_spectrum,
        .on_vu_level        = handle_audio_vu_level,
        .on_about_to_finish = handle_audio_about_to_finish,
        .on_gapless_started = handle_audio_gapless_started,
        .on_eos             = handle_audio_eos,
        .on_error           = handle_audio_error
    };
    mw->audio_engine = audio_engine_create(&ae_cbs, mw);
    audio_engine_set_gapless(mw->audio_engine, mw->settings->gapless_enabled);

    MprisCallbacks mpris_cbs = {
        .on_raise        = handle_mpris_raise,
        .on_quit         = handle_quit,
        .on_play         = handle_play,
        .on_pause        = handle_pause,
        .on_play_pause   = handle_play_pause_toggle,
        .on_stop         = handle_stop,
        .on_next         = handle_next,
        .on_previous     = handle_prev,
        .on_seek_offset  = handle_mpris_seek_offset,
        .on_set_position = handle_seek,
        .on_set_volume   = handle_mpris_set_volume,
        .get_position    = handle_mpris_get_position
    };
    mw->mpris_service = mpris_service_create(&mpris_cbs, mw);

    mw->playlist_manager = playlist_manager_create();
    mw->equalizer_dialog = equalizer_dialog_create(GTK_WINDOW(mw->window), mw->audio_engine);

    GtkWidget *root_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(mw->window), root_vbox);

    MenuToolbarCallbacks mt_cbs = {
        .on_new_playlist      = handle_new_playlist,
        .on_open_files        = handle_open_files,
        .on_quit              = handle_quit,
        .on_edit_cut          = handle_edit_cut,
        .on_edit_copy         = handle_edit_copy,
        .on_edit_paste        = handle_edit_paste,
        .on_restore_view      = handle_restore_view,
        .on_toggle_search     = handle_toggle_search,
        .on_toggle_tag_editor = handle_toggle_tag_editor,
        .on_play_pause        = handle_play_pause_toggle,
        .on_stop              = handle_stop,
        .on_prev              = handle_prev,
        .on_next              = handle_next,
        .on_open_converter    = handle_open_converter_menu,
        .on_open_equalizer    = handle_open_equalizer,
        .on_open_preferences  = handle_open_preferences,
        .on_open_help         = handle_open_help,
        .on_open_about        = handle_open_about
    };
    mw->menu_toolbar = menu_toolbar_create(&mt_cbs, mw);
    gtk_box_pack_start(GTK_BOX(root_vbox), mw->menu_toolbar->container, FALSE, FALSE, 0);

    mw->outer_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    mw->inner_paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);

    mw->file_browser = file_browser_pane_create(mw->settings->default_music_dir,
                                                handle_folder_selected,
                                                handle_read_cd,
                                                mw);

    TrackListCallbacks tl_cbs = {
        .on_selected                = handle_track_selected,
        .on_activated               = handle_track_activated,
        .on_convert_track           = handle_convert_track,
        .on_convert_album           = handle_convert_album,
        .on_share_track             = handle_share_track,
        .on_add_to_playlist         = handle_add_to_playlist,
        .on_enqueue_track           = handle_enqueue_track,
        .on_remove_row              = handle_remove_row,
        .on_clear_active_list       = handle_clear_active_list,
        .on_playlist_selected       = handle_playlist_selected,
        .on_new_playlist_clicked    = handle_new_playlist,
        .on_delete_playlist_clicked = handle_delete_playlist,
        .on_play                    = handle_play,
        .on_pause                   = handle_pause,
        .on_stop                    = handle_stop,
        .on_prev                    = handle_prev,
        .on_next                    = handle_next,
        .on_shuffle_toggled         = handle_shuffle_toggled,
        .on_repeat_changed          = handle_repeat_changed,
        .on_seek                    = handle_seek,
        .on_volume_changed          = handle_volume_changed,
        .on_view_mode_changed       = handle_view_mode_changed
    };
    mw->track_list = track_list_create(&tl_cbs, mw);
    mw->tag_editor = tag_editor_pane_create(handle_tags_saved,
                                            handle_apply_album_tags,
                                            handle_autofill_tags,
                                            mw);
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
