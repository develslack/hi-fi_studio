#include "core/app_settings.h"

static gchar *get_settings_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "hifiStudio", "settings.conf", NULL);
}

static gchar *resolve_default_music_dir(void)
{
    const gchar *music = g_get_user_special_dir(G_USER_DIRECTORY_MUSIC);
    if (music != NULL && g_file_test(music, G_FILE_TEST_IS_DIR)) {
        return g_strdup(music);
    }
    return g_strdup(g_get_home_dir());
}

AppSettings *app_settings_load(void)
{
    AppSettings *s = g_new0(AppSettings, 1);
    s->default_music_dir      = resolve_default_music_dir();
    s->gapless_enabled        = TRUE;
    s->default_convert_format = g_strdup("MP3");
    s->default_convert_dir    = g_strdup("");

    gchar *path = get_settings_path();
    GKeyFile *kf = g_key_file_new();

    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        gchar *dir = g_key_file_get_string(kf, "General", "DefaultMusicDir", NULL);
        if (dir != NULL && *dir != '\0' && g_file_test(dir, G_FILE_TEST_IS_DIR)) {
            g_free(s->default_music_dir);
            s->default_music_dir = dir;
        } else {
            g_free(dir);
        }

        if (g_key_file_has_key(kf, "Playback", "Gapless", NULL)) {
            s->gapless_enabled = g_key_file_get_boolean(kf, "Playback", "Gapless", NULL);
        }

        gchar *fmt = g_key_file_get_string(kf, "Converter", "DefaultFormat", NULL);
        if (fmt != NULL && *fmt != '\0') {
            g_free(s->default_convert_format);
            s->default_convert_format = fmt;
        } else {
            g_free(fmt);
        }

        gchar *out_dir = g_key_file_get_string(kf, "Converter", "DefaultOutputDir", NULL);
        if (out_dir != NULL) {
            g_free(s->default_convert_dir);
            s->default_convert_dir = out_dir;
        }
    }

    g_key_file_free(kf);
    g_free(path);
    return s;
}

void app_settings_save(const AppSettings *settings)
{
    if (settings == NULL) return;

    gchar *path = get_settings_path();
    gchar *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);

    GKeyFile *kf = g_key_file_new();
    g_key_file_set_string(kf, "General", "DefaultMusicDir",
                          settings->default_music_dir ? settings->default_music_dir : "");
    g_key_file_set_boolean(kf, "Playback", "Gapless", settings->gapless_enabled);
    g_key_file_set_string(kf, "Converter", "DefaultFormat",
                          settings->default_convert_format ? settings->default_convert_format : "MP3");
    g_key_file_set_string(kf, "Converter", "DefaultOutputDir",
                          settings->default_convert_dir ? settings->default_convert_dir : "");

    g_key_file_save_to_file(kf, path, NULL);
    g_key_file_free(kf);
    g_free(path);
}

void app_settings_free(AppSettings *settings)
{
    if (settings != NULL) {
        g_free(settings->default_music_dir);
        g_free(settings->default_convert_format);
        g_free(settings->default_convert_dir);
        g_free(settings);
    }
}
