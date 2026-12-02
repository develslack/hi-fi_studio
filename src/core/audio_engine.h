#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include <glib.h>

typedef enum {
    AUDIO_STATE_STOPPED = 0,
    AUDIO_STATE_PLAYING,
    AUDIO_STATE_PAUSED
} AudioState;

typedef struct {
    void (*on_progress)(gdouble pos_sec, gdouble dur_sec, gpointer user_data);
    void (*on_eos)(gpointer user_data);
    void (*on_error)(const gchar *message, gpointer user_data);
} AudioEngineCallbacks;

typedef struct _AudioEngine AudioEngine;

AudioEngine *audio_engine_create(const AudioEngineCallbacks *callbacks, gpointer user_data);
gboolean     audio_engine_play_file(AudioEngine *ae, const gchar *file_path);
void         audio_engine_pause(AudioEngine *ae);
void         audio_engine_resume(AudioEngine *ae);
void         audio_engine_stop(AudioEngine *ae);
void         audio_engine_seek(AudioEngine *ae, gdouble seconds);
void         audio_engine_set_volume(AudioEngine *ae, gdouble volume);
AudioState   audio_engine_get_state(const AudioEngine *ae);
const gchar *audio_engine_get_current_file(const AudioEngine *ae);
void         audio_engine_free(AudioEngine *ae);

#endif /* AUDIO_ENGINE_H */
