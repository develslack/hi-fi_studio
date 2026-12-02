#include "core/audio_engine.h"
#include <gst/gst.h>

struct _AudioEngine {
    GstElement *playbin;
    guint bus_watch_id;
    guint progress_timer_id;
    AudioState state;
    gchar *current_file;
    AudioEngineCallbacks callbacks;
    gpointer user_data;
};

static gboolean on_progress_timeout(gpointer data)
{
    AudioEngine *ae = (AudioEngine *)data;
    if (ae->playbin == NULL || ae->state == AUDIO_STATE_STOPPED) {
        return G_SOURCE_CONTINUE;
    }

    gint64 pos = 0;
    gint64 dur = 0;
    if (gst_element_query_position(ae->playbin, GST_FORMAT_TIME, &pos) &&
        gst_element_query_duration(ae->playbin, GST_FORMAT_TIME, &dur)) {
        if (dur > 0 && ae->callbacks.on_progress != NULL) {
            ae->callbacks.on_progress((gdouble)pos / (gdouble)GST_SECOND,
                                      (gdouble)dur / (gdouble)GST_SECOND,
                                      ae->user_data);
        }
    }

    return G_SOURCE_CONTINUE;
}

static gboolean on_bus_message(GstBus *bus, GstMessage *msg, gpointer data)
{
    (void)bus;
    AudioEngine *ae = (AudioEngine *)data;

    switch (GST_MESSAGE_TYPE(msg)) {
        case GST_MESSAGE_EOS:
            ae->state = AUDIO_STATE_STOPPED;
            gst_element_set_state(ae->playbin, GST_STATE_READY);
            if (ae->callbacks.on_eos != NULL) {
                ae->callbacks.on_eos(ae->user_data);
            }
            break;

        case GST_MESSAGE_ERROR: {
            GError *err = NULL;
            gchar *dbg = NULL;
            gst_message_parse_error(msg, &err, &dbg);
            ae->state = AUDIO_STATE_STOPPED;
            gst_element_set_state(ae->playbin, GST_STATE_NULL);

            if (ae->callbacks.on_error != NULL && err != NULL) {
                ae->callbacks.on_error(err->message, ae->user_data);
            }
            g_clear_error(&err);
            g_free(dbg);
            break;
        }

        default:
            break;
    }

    return TRUE;
}

AudioEngine *audio_engine_create(const AudioEngineCallbacks *callbacks, gpointer user_data)
{
    if (!gst_is_initialized()) {
        gst_init(NULL, NULL);
    }

    AudioEngine *ae = g_new0(AudioEngine, 1);
    if (callbacks != NULL) {
        ae->callbacks = *callbacks;
    }
    ae->user_data = user_data;
    ae->state = AUDIO_STATE_STOPPED;

    ae->playbin = gst_element_factory_make("playbin", "hifi_playbin");
    if (ae->playbin == NULL) {
        g_warning("No se pudo crear el elemento GStreamer 'playbin'. Verifica gst-plugins-base.");
        return ae;
    }

    g_object_set(ae->playbin, "volume", 0.8, NULL);

    GstBus *bus = gst_element_get_bus(ae->playbin);
    ae->bus_watch_id = gst_bus_add_watch(bus, on_bus_message, ae);
    gst_object_unref(bus);

    /* Actualiza barra de progreso cada 250 ms */
    ae->progress_timer_id = g_timeout_add(250, on_progress_timeout, ae);

    return ae;
}

gboolean audio_engine_play_file(AudioEngine *ae, const gchar *file_path)
{
    if (ae == NULL || ae->playbin == NULL || file_path == NULL || *file_path == '\0') {
        return FALSE;
    }

    GError *err = NULL;
    gchar *uri = gst_filename_to_uri(file_path, &err);
    if (uri == NULL) {
        if (ae->callbacks.on_error != NULL && err != NULL) {
            ae->callbacks.on_error(err->message, ae->user_data);
        }
        g_clear_error(&err);
        return FALSE;
    }

    gst_element_set_state(ae->playbin, GST_STATE_READY);
    g_object_set(ae->playbin, "uri", uri, NULL);
    g_free(uri);

    g_free(ae->current_file);
    ae->current_file = g_strdup(file_path);

    GstStateChangeReturn ret = gst_element_set_state(ae->playbin, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        ae->state = AUDIO_STATE_STOPPED;
        if (ae->callbacks.on_error != NULL) {
            ae->callbacks.on_error("No se pudo iniciar la reproducción del archivo.", ae->user_data);
        }
        return FALSE;
    }

    ae->state = AUDIO_STATE_PLAYING;
    return TRUE;
}

void audio_engine_pause(AudioEngine *ae)
{
    if (ae == NULL || ae->playbin == NULL) return;
    if (ae->state == AUDIO_STATE_PLAYING) {
        gst_element_set_state(ae->playbin, GST_STATE_PAUSED);
        ae->state = AUDIO_STATE_PAUSED;
    }
}

void audio_engine_resume(AudioEngine *ae)
{
    if (ae == NULL || ae->playbin == NULL) return;
    if (ae->state == AUDIO_STATE_PAUSED) {
        gst_element_set_state(ae->playbin, GST_STATE_PLAYING);
        ae->state = AUDIO_STATE_PLAYING;
    }
}

void audio_engine_stop(AudioEngine *ae)
{
    if (ae == NULL || ae->playbin == NULL) return;
    gst_element_set_state(ae->playbin, GST_STATE_READY);
    ae->state = AUDIO_STATE_STOPPED;
    if (ae->callbacks.on_progress != NULL) {
        ae->callbacks.on_progress(0.0, 0.0, ae->user_data);
    }
}

void audio_engine_seek(AudioEngine *ae, gdouble seconds)
{
    if (ae == NULL || ae->playbin == NULL || ae->state == AUDIO_STATE_STOPPED) return;
    if (seconds < 0.0) seconds = 0.0;

    gint64 target_ns = (gint64)(seconds * (gdouble)GST_SECOND);
    gst_element_seek_simple(ae->playbin, GST_FORMAT_TIME,
                            GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT,
                            target_ns);
}

void audio_engine_set_volume(AudioEngine *ae, gdouble volume)
{
    if (ae == NULL || ae->playbin == NULL) return;
    if (volume < 0.0) volume = 0.0;
    if (volume > 1.0) volume = 1.0;
    g_object_set(ae->playbin, "volume", volume, NULL);
}

AudioState audio_engine_get_state(const AudioEngine *ae)
{
    return (ae != NULL) ? ae->state : AUDIO_STATE_STOPPED;
}

const gchar *audio_engine_get_current_file(const AudioEngine *ae)
{
    return (ae != NULL) ? ae->current_file : NULL;
}

void audio_engine_free(AudioEngine *ae)
{
    if (ae == NULL) return;

    if (ae->progress_timer_id > 0) {
        g_source_remove(ae->progress_timer_id);
        ae->progress_timer_id = 0;
    }
    if (ae->bus_watch_id > 0) {
        g_source_remove(ae->bus_watch_id);
        ae->bus_watch_id = 0;
    }
    if (ae->playbin != NULL) {
        gst_element_set_state(ae->playbin, GST_STATE_NULL);
        gst_object_unref(ae->playbin);
        ae->playbin = NULL;
    }

    g_free(ae->current_file);
    g_free(ae);
}
