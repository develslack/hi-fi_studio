#include "core/playlist_manager.h"
#include <glib/gstdio.h>
#include <string.h>

struct _PlaylistManager {
    gchar *playlists_dir;
};

static gboolean is_valid_playlist_name(const gchar *name)
{
    if (name == NULL || *name == '\0') return FALSE;
    if (g_strcmp0(name, ".") == 0 || g_strcmp0(name, "..") == 0) return FALSE;
    if (strchr(name, '/') != NULL || strchr(name, '\\') != NULL) return FALSE;
    return TRUE;
}

static gchar *build_playlist_filepath(PlaylistManager *pm, const gchar *name)
{
    gchar *filename = g_strdup_printf("%s.m3u", name);
    gchar *full_path = g_build_filename(pm->playlists_dir, filename, NULL);
    g_free(filename);
    return full_path;
}

static gint compare_str_ptr(gconstpointer a, gconstpointer b)
{
    const gchar *sa = *(const gchar * const *)a;
    const gchar *sb = *(const gchar * const *)b;
    return g_utf8_collate(sa, sb);
}

static gboolean write_tracks_to_file(const gchar *filepath, GPtrArray *tracks, gchar **error_msg)
{
    GString *content = g_string_new("#EXTM3U\n");
    for (guint i = 0; i < tracks->len; i++) {
        const gchar *line = (const gchar *)g_ptr_array_index(tracks, i);
        g_string_append(content, line);
        g_string_append_c(content, '\n');
    }

    GError *err = NULL;
    gboolean ok = g_file_set_contents(filepath, content->str, (gssize)content->len, &err);
    if (!ok && error_msg != NULL) {
        *error_msg = g_strdup(err ? err->message : "No se pudo escribir el archivo de lista.");
    }
    g_clear_error(&err);
    g_string_free(content, TRUE);
    return ok;
}

PlaylistManager *playlist_manager_create(void)
{
    PlaylistManager *pm = g_new0(PlaylistManager, 1);
    pm->playlists_dir = g_build_filename(g_get_user_config_dir(), "hifiStudio", "playlists", NULL);
    g_mkdir_with_parents(pm->playlists_dir, 0755);
    return pm;
}

void playlist_manager_free(PlaylistManager *pm)
{
    if (pm != NULL) {
        g_free(pm->playlists_dir);
        g_free(pm);
    }
}

GPtrArray *playlist_manager_get_names(PlaylistManager *pm)
{
    GPtrArray *names = g_ptr_array_new_with_free_func(g_free);
    if (pm == NULL || pm->playlists_dir == NULL) return names;

    GDir *dir = g_dir_open(pm->playlists_dir, 0, NULL);
    if (dir == NULL) return names;

    const gchar *entry = NULL;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (g_str_has_suffix(entry, ".m3u")) {
            gsize len = strlen(entry);
            if (len > 4) {
                g_ptr_array_add(names, g_strndup(entry, len - 4));
            }
        }
    }
    g_dir_close(dir);

    g_ptr_array_sort(names, compare_str_ptr);
    return names;
}

gint playlist_manager_get_count(PlaylistManager *pm)
{
    GPtrArray *names = playlist_manager_get_names(pm);
    gint count = (gint)names->len;
    g_ptr_array_unref(names);
    return count;
}

gboolean playlist_manager_exists(PlaylistManager *pm, const gchar *name)
{
    if (pm == NULL || !is_valid_playlist_name(name)) return FALSE;
    gchar *path = build_playlist_filepath(pm, name);
    gboolean exists = g_file_test(path, G_FILE_TEST_IS_REGULAR);
    g_free(path);
    return exists;
}

gboolean playlist_manager_create_list(PlaylistManager *pm, const gchar *name, gchar **error_msg)
{
    if (pm == NULL) return FALSE;

    gchar *clean = g_strdup(name ? name : "");
    g_strstrip(clean);

    if (!is_valid_playlist_name(clean)) {
        if (error_msg != NULL) {
            *error_msg = g_strdup("Nombre de lista inválido. Evita dejarlo vacío o usar '/' o '\\'.");
        }
        g_free(clean);
        return FALSE;
    }

    if (playlist_manager_exists(pm, clean)) {
        if (error_msg != NULL) {
            *error_msg = g_strdup_printf("Ya existe una lista llamada '%s'.", clean);
        }
        g_free(clean);
        return FALSE;
    }

    gchar *path = build_playlist_filepath(pm, clean);
    GPtrArray *empty = g_ptr_array_new_with_free_func(g_free);
    gboolean ok = write_tracks_to_file(path, empty, error_msg);
    g_ptr_array_unref(empty);
    g_free(path);
    g_free(clean);
    return ok;
}

gboolean playlist_manager_delete_list(PlaylistManager *pm, const gchar *name, gchar **error_msg)
{
    if (pm == NULL || !is_valid_playlist_name(name)) return FALSE;

    gchar *path = build_playlist_filepath(pm, name);
    gboolean ok = (g_unlink(path) == 0);
    if (!ok && error_msg != NULL) {
        *error_msg = g_strdup("No se pudo eliminar el archivo de la lista de reproducción.");
    }
    g_free(path);
    return ok;
}

GPtrArray *playlist_manager_get_tracks(PlaylistManager *pm, const gchar *name)
{
    GPtrArray *tracks = g_ptr_array_new_with_free_func(g_free);
    if (pm == NULL || !is_valid_playlist_name(name)) return tracks;

    gchar *path = build_playlist_filepath(pm, name);
    gchar *contents = NULL;
    if (g_file_get_contents(path, &contents, NULL, NULL)) {
        gchar **lines = g_strsplit(contents, "\n", -1);
        for (gsize i = 0; lines[i] != NULL; i++) {
            g_strstrip(lines[i]);
            if (lines[i][0] == '\0' || lines[i][0] == '#') {
                continue;
            }
            g_ptr_array_add(tracks, g_strdup(lines[i]));
        }
        g_strfreev(lines);
        g_free(contents);
    }

    g_free(path);
    return tracks;
}

gboolean playlist_manager_add_track(PlaylistManager *pm, const gchar *name,
                                    const gchar *file_path, gchar **error_msg)
{
    if (pm == NULL || !is_valid_playlist_name(name) || file_path == NULL || *file_path == '\0') {
        if (error_msg != NULL) {
            *error_msg = g_strdup("Datos inválidos para añadir la pista a la lista.");
        }
        return FALSE;
    }

    if (!playlist_manager_exists(pm, name)) {
        if (!playlist_manager_create_list(pm, name, error_msg)) {
            return FALSE;
        }
    }

    GPtrArray *tracks = playlist_manager_get_tracks(pm, name);
    for (guint i = 0; i < tracks->len; i++) {
        const gchar *existing = (const gchar *)g_ptr_array_index(tracks, i);
        if (g_strcmp0(existing, file_path) == 0) {
            if (error_msg != NULL) {
                *error_msg = g_strdup_printf("La pista ya está incluida en la lista '%s'.", name);
            }
            g_ptr_array_unref(tracks);
            return FALSE;
        }
    }

    g_ptr_array_add(tracks, g_strdup(file_path));
    gchar *path = build_playlist_filepath(pm, name);
    gboolean ok = write_tracks_to_file(path, tracks, error_msg);

    g_free(path);
    g_ptr_array_unref(tracks);
    return ok;
}

gboolean playlist_manager_remove_track_at(PlaylistManager *pm, const gchar *name,
                                          gint index, gchar **error_msg)
{
    if (pm == NULL || !is_valid_playlist_name(name) || index < 0) return FALSE;

    GPtrArray *tracks = playlist_manager_get_tracks(pm, name);
    if ((guint)index >= tracks->len) {
        g_ptr_array_unref(tracks);
        return FALSE;
    }

    g_ptr_array_remove_index(tracks, (guint)index);
    gchar *path = build_playlist_filepath(pm, name);
    gboolean ok = write_tracks_to_file(path, tracks, error_msg);

    g_free(path);
    g_ptr_array_unref(tracks);
    return ok;
}
