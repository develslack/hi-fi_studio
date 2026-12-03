#ifndef APP_SETTINGS_H
#define APP_SETTINGS_H

#include <glib.h>

typedef struct {
    gchar *default_music_dir;
    gboolean gapless_enabled;
    gchar *default_convert_format; /* "FLAC", "MP3", "OGG", "WAV" */
    gchar *default_convert_dir;    /* Vacío = misma carpeta del álbum */
} AppSettings;

AppSettings *app_settings_load(void);
void         app_settings_save(const AppSettings *settings);
void         app_settings_free(AppSettings *settings);

#endif /* APP_SETTINGS_H */
