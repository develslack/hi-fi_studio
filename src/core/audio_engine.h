#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <glib.h>

#define AUDIO_EQ_BANDS 10
#define AUDIO_SPECTRUM_BANDS 24

typedef enum {
    AUDIO_STATE_STOPPED = 0,
    AUDIO_STATE_PLAYING,
    AUDIO_STATE_PAUSED
} AudioState;

typedef struct {
    void   (*on_progress)(gdouble pos_sec, gdouble dur_sec, gpointer user_data);
    void   (*on_spectrum)(const gdouble *levels, gint num_bands, gpointer user_data);
    void   (*on_vu_level)(gdouble left_norm, gdouble right_norm, gpointer user_data);
    gchar *(*on_about_to_finish)(gpointer user_data);
    void   (*on_gapless_started)(const gchar *new_file_path, gpointer user_data);
    void   (*on_eos)(gpointer user_data);
    void   (*on_error)(const gchar *message, gpointer user_data);
} AudioEngineCallbacks;

typedef struct _AudioEngine AudioEngine;

AudioEngine *audio_engine_create(const AudioEngineCallbacks *callbacks, gpointer user_data);
gboolean     audio_engine_play_file(AudioEngine *ae, const gchar *file_path);
void         audio_engine_pause(AudioEngine *ae);
void         audio_engine_resume(AudioEngine *ae);
void         audio_engine_stop(AudioEngine *ae);
void         audio_engine_seek(AudioEngine *ae, gdouble seconds);
void         audio_engine_set_volume(AudioEngine *ae, gdouble volume);
gdouble      audio_engine_get_volume(const AudioEngine *ae);
gdouble      audio_engine_get_position(const AudioEngine *ae);
void         audio_engine_set_gapless(AudioEngine *ae, gboolean enabled);
AudioState   audio_engine_get_state(const AudioEngine *ae);
const gchar *audio_engine_get_current_file(const AudioEngine *ae);

/* Ecualizador de 10 bandas */
void         audio_engine_set_eq_enabled(AudioEngine *ae, gboolean enabled);
gboolean     audio_engine_get_eq_enabled(const AudioEngine *ae);
void         audio_engine_set_eq_band(AudioEngine *ae, gint band_index, gdouble gain_db);
void         audio_engine_set_eq_bands(AudioEngine *ae, const gdouble gains[AUDIO_EQ_BANDS]);
void         audio_engine_get_eq_bands(const AudioEngine *ae, gdouble out_gains[AUDIO_EQ_BANDS]);

void         audio_engine_free(AudioEngine *ae);

#endif /* AUDIO_ENGINE_H */
