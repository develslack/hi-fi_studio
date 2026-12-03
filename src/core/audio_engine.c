#include "core/audio_engine.h"
#include <gst/gst.h>

struct _AudioEngine {
    GMutex lock;
    GstElement *playbin;
    GstElement *filter_bin;
    GstElement *equalizer;
    GstElement *level;
    GstElement *spectrum;
    gboolean eq_enabled;
    gboolean gapless_enabled;
    gdouble eq_gains[AUDIO_EQ_BANDS];
    guint bus_watch_id;
    guint progress_timer_id;
    AudioState state;
    gchar *current_file;
    gchar *pending_gapless_file;
    AudioEngineCallbacks callbacks;
    gpointer user_data;
};

static gchar *build_playable_uri(const gchar *path_or_uri, GError **err)
{
    if (path_or_uri == NULL) return NULL;
    if (g_str_has_prefix(path_or_uri, "cdda://")) {
        return g_strdup(path_or_uri);
    }
    return gst_filename_to_uri(path_or_uri, err);
}

static void apply_eq_to_element(AudioEngine *ae)
{
    if (ae == NULL || ae->equalizer == NULL) return;

    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        gchar prop_name[16];
        g_snprintf(prop_name, sizeof(prop_name), "band%d", i);
        gdouble val = ae->eq_enabled ? ae->eq_gains[i] : 0.0;
        g_object_set(ae->equalizer, prop_name, val, NULL);
    }
}

static void emit_zero_meters(AudioEngine *ae)
{
    if (ae == NULL) return;
    if (ae->callbacks.on_spectrum != NULL) {
        gdouble zeros[AUDIO_SPECTRUM_BANDS] = { 0.0 };
        ae->callbacks.on_spectrum(zeros, AUDIO_SPECTRUM_BANDS, ae->user_data);
    }
    if (ae->callbacks.on_vu_level != NULL) {
        ae->callbacks.on_vu_level(0.0, 0.0, ae->user_data);
    }
}

static gdouble db_to_vu_norm(gdouble db)
{
    /* Escala estilo vúmetro clásico: -42 dB = 0.0 hasta +2 dB = 1.0 */
    gdouble norm = (db + 42.0) / 44.0;
    return CLAMP(norm, 0.0, 1.0);
}

static void parse_and_emit_vu_level(AudioEngine *ae, const GstStructure *st)
{
    if (ae->callbacks.on_vu_level == NULL) return;

    const GValue *list_val = gst_structure_get_value(st, "rms");
    if (list_val == NULL) {
        list_val = gst_structure_get_value(st, "peak");
    }
    if (list_val == NULL) return;

    gdouble left_db  = -90.0;
    gdouble right_db = -90.0;

    if (G_VALUE_HOLDS_BOXED(list_val)) {
        GValueArray *arr = (GValueArray *)g_value_get_boxed(list_val);
        if (arr != NULL && arr->n_values > 0) {
            left_db  = g_value_get_double(&arr->values[0]);
            right_db = (arr->n_values > 1) ? g_value_get_double(&arr->values[1]) : left_db;
        }
    } else if (GST_VALUE_HOLDS_LIST(list_val)) {
        guint n = gst_value_list_get_size(list_val);
        if (n > 0) {
            left_db  = g_value_get_double(gst_value_list_get_value(list_val, 0));
            right_db = (n > 1) ? g_value_get_double(gst_value_list_get_value(list_val, 1)) : left_db;
        }
    }

    ae->callbacks.on_vu_level(db_to_vu_norm(left_db), db_to_vu_norm(right_db), ae->user_data);
}

static void on_playbin_about_to_finish(GstElement *playbin, gpointer data)
{
    AudioEngine *ae = (AudioEngine *)data;

    g_mutex_lock(&ae->lock);
    gboolean enabled = ae->gapless_enabled;
    g_mutex_unlock(&ae->lock);

    if (!enabled || ae->callbacks.on_about_to_finish == NULL) {
        return;
    }

    gchar *next_path = ae->callbacks.on_about_to_finish(ae->user_data);
    if (next_path == NULL || *next_path == '\0') {
        g_free(next_path);
        return;
    }

    gchar *uri = build_playable_uri(next_path, NULL);
    if (uri != NULL) {
        g_mutex_lock(&ae->lock);
        g_free(ae->pending_gapless_file);
        ae->pending_gapless_file = next_path;
        g_mutex_unlock(&ae->lock);

        g_object_set(playbin, "uri", uri, NULL);
        g_free(uri);
    } else {
        g_free(next_path);
    }
}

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
        case GST_MESSAGE_ELEMENT: {
            const GstStructure *st = gst_message_get_structure(msg);
            if (st != NULL && ae->state == AUDIO_STATE_PLAYING) {
                if (gst_structure_has_name(st, "spectrum") &&
                    ae->callbacks.on_spectrum != NULL) {
                    const GValue *magnitudes = gst_structure_get_value(st, "magnitude");
                    if (magnitudes != NULL && GST_VALUE_HOLDS_LIST(magnitudes)) {
                        guint count = gst_value_list_get_size(magnitudes);
                        gdouble levels[AUDIO_SPECTRUM_BANDS] = { 0.0 };
                        guint n = MIN(count, (guint)AUDIO_SPECTRUM_BANDS);
                        for (guint i = 0; i < n; i++) {
                            const GValue *v = gst_value_list_get_value(magnitudes, i);
                            gfloat db = g_value_get_float(v);
                            gdouble norm = ((gdouble)db + 75.0) / 75.0;
                            levels[i] = CLAMP(norm, 0.0, 1.0);
                        }
                        ae->callbacks.on_spectrum(levels, AUDIO_SPECTRUM_BANDS, ae->user_data);
                    }
                } else if (gst_structure_has_name(st, "level")) {
                    parse_and_emit_vu_level(ae, st);
                }
            }
            break;
        }

        case GST_MESSAGE_STREAM_START: {
            g_mutex_lock(&ae->lock);
            gchar *gapless_file = ae->pending_gapless_file;
            ae->pending_gapless_file = NULL;
            g_mutex_unlock(&ae->lock);

            if (gapless_file != NULL) {
                g_free(ae->current_file);
                ae->current_file = gapless_file;
                ae->state = AUDIO_STATE_PLAYING;
                if (ae->callbacks.on_gapless_started != NULL) {
                    ae->callbacks.on_gapless_started(ae->current_file, ae->user_data);
                }
            }
            break;
        }

        case GST_MESSAGE_EOS:
            g_mutex_lock(&ae->lock);
            g_clear_pointer(&ae->pending_gapless_file, g_free);
            g_mutex_unlock(&ae->lock);

            ae->state = AUDIO_STATE_STOPPED;
            gst_element_set_state(ae->playbin, GST_STATE_READY);
            emit_zero_meters(ae);
            if (ae->callbacks.on_eos != NULL) {
                ae->callbacks.on_eos(ae->user_data);
            }
            break;

        case GST_MESSAGE_ERROR: {
            GError *err = NULL;
            gchar *dbg = NULL;
            gst_message_parse_error(msg, &err, &dbg);

            g_mutex_lock(&ae->lock);
            g_clear_pointer(&ae->pending_gapless_file, g_free);
            g_mutex_unlock(&ae->lock);

            ae->state = AUDIO_STATE_STOPPED;
            gst_element_set_state(ae->playbin, GST_STATE_NULL);
            emit_zero_meters(ae);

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
    g_mutex_init(&ae->lock);
    if (callbacks != NULL) {
        ae->callbacks = *callbacks;
    }
    ae->user_data = user_data;
    ae->state = AUDIO_STATE_STOPPED;
    ae->eq_enabled = TRUE;
    ae->gapless_enabled = TRUE;

    ae->playbin = gst_element_factory_make("playbin", "hifi_playbin");
    if (ae->playbin == NULL) {
        g_warning("No se pudo crear el elemento GStreamer 'playbin'. Verifica gst-plugins-base.");
        return ae;
    }

    g_object_set(ae->playbin, "volume", 0.8, NULL);
    g_signal_connect(ae->playbin, "about-to-finish",
                     G_CALLBACK(on_playbin_about_to_finish), ae);

    /* Cadena de filtro de audio: equalizer-10bands -> level -> spectrum (gst-plugins-good) */
    ae->equalizer = gst_element_factory_make("equalizer-10bands", "hifi_equalizer");
    ae->level     = gst_element_factory_make("level", "hifi_level");
    ae->spectrum  = gst_element_factory_make("spectrum", "hifi_spectrum");

    if (ae->level != NULL) {
        g_object_set(ae->level,
                     "post-messages", TRUE,
                     "interval", (guint64)(35 * GST_MSECOND),
                     NULL);
    }

    if (ae->spectrum != NULL) {
        g_object_set(ae->spectrum,
                     "bands", (guint)AUDIO_SPECTRUM_BANDS,
                     "threshold", -75,
                     "interval", (guint64)(35 * GST_MSECOND),
                     "post-messages", TRUE,
                     "message-magnitude", TRUE,
                     NULL);
    }

    GstElement *chain[3];
    gint chain_len = 0;
    if (ae->equalizer != NULL) chain[chain_len++] = ae->equalizer;
    if (ae->level != NULL)     chain[chain_len++] = ae->level;
    if (ae->spectrum != NULL)  chain[chain_len++] = ae->spectrum;

    if (chain_len > 0) {
        ae->filter_bin = gst_bin_new("hifi_filter_bin");
        for (gint i = 0; i < chain_len; i++) {
            gst_bin_add(GST_BIN(ae->filter_bin), chain[i]);
            if (i > 0) {
                gst_element_link(chain[i - 1], chain[i]);
            }
        }

        GstPad *sink_pad = gst_element_get_static_pad(chain[0], "sink");
        GstPad *src_pad  = gst_element_get_static_pad(chain[chain_len - 1], "src");
        gst_element_add_pad(ae->filter_bin, gst_ghost_pad_new("sink", sink_pad));
        gst_element_add_pad(ae->filter_bin, gst_ghost_pad_new("src", src_pad));
        gst_object_unref(sink_pad);
        gst_object_unref(src_pad);

        gst_object_ref_sink(ae->filter_bin);
        g_object_set(ae->playbin, "audio-filter", ae->filter_bin, NULL);
        apply_eq_to_element(ae);
    }

    GstBus *bus = gst_element_get_bus(ae->playbin);
    ae->bus_watch_id = gst_bus_add_watch(bus, on_bus_message, ae);
    gst_object_unref(bus);

    ae->progress_timer_id = g_timeout_add(250, on_progress_timeout, ae);

    return ae;
}

gboolean audio_engine_play_file(AudioEngine *ae, const gchar *file_path)
{
    if (ae == NULL || ae->playbin == NULL || file_path == NULL || *file_path == '\0') {
        return FALSE;
    }

    GError *err = NULL;
    gchar *uri = build_playable_uri(file_path, &err);
    if (uri == NULL) {
        if (ae->callbacks.on_error != NULL && err != NULL) {
            ae->callbacks.on_error(err->message, ae->user_data);
        }
        g_clear_error(&err);
        return FALSE;
    }

    g_mutex_lock(&ae->lock);
    g_clear_pointer(&ae->pending_gapless_file, g_free);
    g_mutex_unlock(&ae->lock);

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
        emit_zero_meters(ae);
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

    g_mutex_lock(&ae->lock);
    g_clear_pointer(&ae->pending_gapless_file, g_free);
    g_mutex_unlock(&ae->lock);

    gst_element_set_state(ae->playbin, GST_STATE_READY);
    ae->state = AUDIO_STATE_STOPPED;
    emit_zero_meters(ae);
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

gdouble audio_engine_get_volume(const AudioEngine *ae)
{
    if (ae == NULL || ae->playbin == NULL) return 0.8;
    gdouble vol = 0.8;
    g_object_get(ae->playbin, "volume", &vol, NULL);
    return vol;
}

gdouble audio_engine_get_position(const AudioEngine *ae)
{
    if (ae == NULL || ae->playbin == NULL || ae->state == AUDIO_STATE_STOPPED) return 0.0;
    gint64 pos = 0;
    if (gst_element_query_position(ae->playbin, GST_FORMAT_TIME, &pos) && pos > 0) {
        return (gdouble)pos / (gdouble)GST_SECOND;
    }
    return 0.0;
}

void audio_engine_set_gapless(AudioEngine *ae, gboolean enabled)
{
    if (ae == NULL) return;
    g_mutex_lock(&ae->lock);
    ae->gapless_enabled = enabled;
    g_mutex_unlock(&ae->lock);
}

AudioState audio_engine_get_state(const AudioEngine *ae)
{
    return (ae != NULL) ? ae->state : AUDIO_STATE_STOPPED;
}

const gchar *audio_engine_get_current_file(const AudioEngine *ae)
{
    return (ae != NULL) ? ae->current_file : NULL;
}

void audio_engine_set_eq_enabled(AudioEngine *ae, gboolean enabled)
{
    if (ae == NULL) return;
    ae->eq_enabled = enabled;
    apply_eq_to_element(ae);
}

gboolean audio_engine_get_eq_enabled(const AudioEngine *ae)
{
    return (ae != NULL) ? ae->eq_enabled : FALSE;
}

void audio_engine_set_eq_band(AudioEngine *ae, gint band_index, gdouble gain_db)
{
    if (ae == NULL || band_index < 0 || band_index >= AUDIO_EQ_BANDS) return;
    ae->eq_gains[band_index] = CLAMP(gain_db, -24.0, 12.0);

    if (ae->equalizer != NULL) {
        gchar prop_name[16];
        g_snprintf(prop_name, sizeof(prop_name), "band%d", band_index);
        gdouble val = ae->eq_enabled ? ae->eq_gains[band_index] : 0.0;
        g_object_set(ae->equalizer, prop_name, val, NULL);
    }
}

void audio_engine_set_eq_bands(AudioEngine *ae, const gdouble gains[AUDIO_EQ_BANDS])
{
    if (ae == NULL || gains == NULL) return;
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        ae->eq_gains[i] = CLAMP(gains[i], -24.0, 12.0);
    }
    apply_eq_to_element(ae);
}

void audio_engine_get_eq_bands(const AudioEngine *ae, gdouble out_gains[AUDIO_EQ_BANDS])
{
    if (ae == NULL || out_gains == NULL) return;
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        out_gains[i] = ae->eq_gains[i];
    }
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
    if (ae->filter_bin != NULL) {
        gst_object_unref(ae->filter_bin);
        ae->filter_bin = NULL;
        ae->equalizer = NULL;
        ae->level = NULL;
        ae->spectrum = NULL;
    }

    g_free(ae->current_file);
    g_free(ae->pending_gapless_file);
    g_mutex_clear(&ae->lock);
    g_free(ae);
}
