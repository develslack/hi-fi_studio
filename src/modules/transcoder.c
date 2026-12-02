#include "modules/transcoder.h"
#include "modules/tagger.h"
#include <glib/gstdio.h>
#include <gst/gst.h>
#include <string.h>

struct _TranscodeJob {
    GMutex lock;
    gboolean cancelled;
    GThread *thread;
    TranscodeOptions opts;
    TranscodeCallbacks callbacks;
    gpointer user_data;
};

typedef struct {
    TranscodeJob *job;
    gdouble fraction;
    gchar *status_text;
} ProgressIdleData;

typedef struct {
    TranscodeJob *job;
    gboolean success;
    gboolean cancelled;
    gint converted_count;
    gchar *error_msg;
} FinishedIdleData;

void transcode_options_clear(TranscodeOptions *opts)
{
    if (opts == NULL) return;
    g_clear_pointer(&opts->source_path, g_free);
    g_clear_pointer(&opts->output_dir, g_free);
}

static gboolean is_job_cancelled(TranscodeJob *job)
{
    g_mutex_lock(&job->lock);
    gboolean c = job->cancelled;
    g_mutex_unlock(&job->lock);
    return c;
}

static gboolean emit_progress_idle(gpointer data)
{
    ProgressIdleData *pd = (ProgressIdleData *)data;
    if (pd->job->callbacks.on_progress != NULL) {
        pd->job->callbacks.on_progress(pd->fraction, pd->status_text, pd->job->user_data);
    }
    g_free(pd->status_text);
    g_free(pd);
    return G_SOURCE_REMOVE;
}

static gboolean emit_finished_idle(gpointer data)
{
    FinishedIdleData *fd = (FinishedIdleData *)data;
    if (fd->job->callbacks.on_finished != NULL) {
        fd->job->callbacks.on_finished(fd->success, fd->cancelled,
                                       fd->converted_count, fd->error_msg,
                                       fd->job->user_data);
    }
    g_free(fd->error_msg);
    g_free(fd);
    return G_SOURCE_REMOVE;
}

static void post_progress(TranscodeJob *job, gdouble fraction, const gchar *text)
{
    ProgressIdleData *pd = g_new0(ProgressIdleData, 1);
    pd->job = job;
    pd->fraction = CLAMP(fraction, 0.0, 1.0);
    pd->status_text = g_strdup(text);
    g_idle_add(emit_progress_idle, pd);
}

static void post_finished(TranscodeJob *job, gboolean success, gboolean cancelled,
                          gint converted_count, const gchar *error_msg)
{
    FinishedIdleData *fd = g_new0(FinishedIdleData, 1);
    fd->job = job;
    fd->success = success;
    fd->cancelled = cancelled;
    fd->converted_count = converted_count;
    fd->error_msg = g_strdup(error_msg);
    g_idle_add(emit_finished_idle, fd);
}

static gboolean is_supported_input_audio(const gchar *filename)
{
    const gchar *dot = strrchr(filename, '.');
    if (dot == NULL || dot[1] == '\0') return FALSE;

    const gchar *ext = dot + 1;
    const gchar *exts[] = { "mp3", "ogg", "flac", "wav", "m4a", "opus", "aac", "wma", "ape" };
    for (gsize i = 0; i < G_N_ELEMENTS(exts); i++) {
        if (g_ascii_strcasecmp(ext, exts[i]) == 0) return TRUE;
    }
    return FALSE;
}

static const gchar *format_extension(TranscodeFormat fmt)
{
    switch (fmt) {
        case TRANSCODE_FMT_FLAC: return "flac";
        case TRANSCODE_FMT_MP3:  return "mp3";
        case TRANSCODE_FMT_OGG:  return "ogg";
        case TRANSCODE_FMT_WAV:  return "wav";
        default:                 return "mp3";
    }
}

static gchar *build_output_filepath(const gchar *in_path, const gchar *out_dir, TranscodeFormat fmt)
{
    gchar *base = g_path_get_basename(in_path);
    gchar *dot = strrchr(base, '.');
    if (dot != NULL) *dot = '\0';

    const gchar *ext = format_extension(fmt);
    gchar *out_name = g_strdup_printf("%s.%s", base, ext);
    gchar *out_path = g_build_filename(out_dir, out_name, NULL);

    /* Evitar pisar el archivo origen si carpeta y extensión coinciden */
    if (g_strcmp0(in_path, out_path) == 0) {
        g_free(out_name);
        g_free(out_path);
        out_name = g_strdup_printf("%s_converted.%s", base, ext);
        out_path = g_build_filename(out_dir, out_name, NULL);
    }

    g_free(out_name);
    g_free(base);
    return out_path;
}

static void on_decodebin_pad_added(GstElement *decodebin, GstPad *new_pad, gpointer user_data)
{
    (void)decodebin;
    GstElement *audioconvert = (GstElement *)user_data;
    GstPad *sink_pad = gst_element_get_static_pad(audioconvert, "sink");

    if (gst_pad_is_linked(sink_pad)) {
        gst_object_unref(sink_pad);
        return;
    }

    GstCaps *caps = gst_pad_get_current_caps(new_pad);
    if (caps == NULL) {
        caps = gst_pad_query_caps(new_pad, NULL);
    }

    if (caps != NULL) {
        GstStructure *str = gst_caps_get_structure(caps, 0);
        const gchar *name = gst_structure_get_name(str);
        if (g_str_has_prefix(name, "audio/")) {
            gst_pad_link(new_pad, sink_pad);
        }
        gst_caps_unref(caps);
    }

    gst_object_unref(sink_pad);
}

static gboolean build_encoder_tail(GstElement *pipeline, GstElement *upstream,
                                   const TranscodeOptions *opts, gchar **out_err)
{
    if (opts->format == TRANSCODE_FMT_FLAC) {
        GstElement *enc = gst_element_factory_make("flacenc", "enc");
        if (enc == NULL) {
            *out_err = g_strdup("No se encontró el codificador GStreamer 'flacenc' (gst-plugins-good).");
            return FALSE;
        }
        guint level = (opts->quality_index == 0) ? 8 : (opts->quality_index == 1 ? 5 : 0);
        g_object_set(enc, "quality", level, NULL);
        gst_bin_add(GST_BIN(pipeline), enc);
        return gst_element_link(upstream, enc);
    }

    if (opts->format == TRANSCODE_FMT_WAV) {
        GstElement *enc = gst_element_factory_make("wavenc", "enc");
        if (enc == NULL) {
            *out_err = g_strdup("No se encontró el codificador GStreamer 'wavenc' (gst-plugins-good).");
            return FALSE;
        }
        gst_bin_add(GST_BIN(pipeline), enc);
        return gst_element_link(upstream, enc);
    }

    if (opts->format == TRANSCODE_FMT_OGG) {
        GstElement *enc = gst_element_factory_make("vorbisenc", "enc");
        GstElement *mux = gst_element_factory_make("oggmux", "mux");
        if (enc == NULL || mux == NULL) {
            if (enc) gst_object_unref(enc);
            if (mux) gst_object_unref(mux);
            *out_err = g_strdup("No se encontraron 'vorbisenc'/'oggmux' (gst-plugins-base).");
            return FALSE;
        }
        gfloat q = (opts->quality_index == 0) ? 0.8f : (opts->quality_index == 1 ? 0.6f : 0.4f);
        g_object_set(enc, "quality", q, NULL);
        gst_bin_add_many(GST_BIN(pipeline), enc, mux, NULL);
        return gst_element_link_many(upstream, enc, mux, NULL);
    }

    /* TRANSCODE_FMT_MP3: prioriza lamemp3enc, con respaldo en avenc_mp3 (gst-libav) */
    GstElement *enc = gst_element_factory_make("lamemp3enc", "enc");
    if (enc != NULL) {
        if (opts->quality_index == 3) {
            g_object_set(enc, "target", 0, "quality", 0.0f, NULL); /* VBR V0 */
        } else {
            gint kbps = (opts->quality_index == 0) ? 320 :
                        (opts->quality_index == 1) ? 256 : 192;
            g_object_set(enc, "target", 1, "bitrate", kbps, "cbr", TRUE, NULL);
        }
        gst_bin_add(GST_BIN(pipeline), enc);
        return gst_element_link(upstream, enc);
    }

    enc = gst_element_factory_make("avenc_mp3", "enc");
    if (enc != NULL) {
        gint bps = (opts->quality_index == 0) ? 320000 :
                   (opts->quality_index == 1) ? 256000 :
                   (opts->quality_index == 2) ? 192000 : 245000;
        g_object_set(enc, "bitrate", bps, NULL);
        gst_bin_add(GST_BIN(pipeline), enc);
        return gst_element_link(upstream, enc);
    }

    *out_err = g_strdup("No se encontró un codificador MP3 ('lamemp3enc' o 'avenc_mp3').");
    return FALSE;
}

static gboolean convert_single_file(TranscodeJob *job, const gchar *in_path,
                                    gint file_idx, gint total_files, gchar **out_err)
{
    gchar *base_name = g_path_get_basename(in_path);
    gchar *out_path = build_output_filepath(in_path, job->opts.output_dir, job->opts.format);

    GError *uri_err = NULL;
    gchar *uri = gst_filename_to_uri(in_path, &uri_err);
    if (uri == NULL) {
        *out_err = g_strdup(uri_err ? uri_err->message : "URI inválida.");
        g_clear_error(&uri_err);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    GstElement *pipeline = gst_pipeline_new("hifi_transcode_pipeline");
    GstElement *dec      = gst_element_factory_make("uridecodebin", "dec");
    GstElement *conv     = gst_element_factory_make("audioconvert", "conv");
    GstElement *resamp   = gst_element_factory_make("audioresample", "resamp");
    GstElement *sink     = gst_element_factory_make("filesink", "sink");

    if (!pipeline || !dec || !conv || !resamp || !sink) {
        if (pipeline) gst_object_unref(pipeline);
        if (dec)      gst_object_unref(dec);
        if (conv)     gst_object_unref(conv);
        if (resamp)   gst_object_unref(resamp);
        if (sink)     gst_object_unref(sink);
        *out_err = g_strdup("No se pudieron instanciar los elementos base de GStreamer.");
        g_free(uri);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    g_object_set(dec, "uri", uri, NULL);
    g_object_set(sink, "location", out_path, NULL);
    g_free(uri);

    gst_bin_add_many(GST_BIN(pipeline), dec, conv, resamp, sink, NULL);
    g_signal_connect(dec, "pad-added", G_CALLBACK(on_decodebin_pad_added), conv);

    GstElement *tail_upstream = resamp;
    if (!gst_element_link(conv, resamp)) {
        *out_err = g_strdup("Error al enlazar audioconvert -> audioresample.");
        gst_object_unref(pipeline);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    if (job->opts.sample_rate > 0 || job->opts.channels > 0) {
        GstElement *capsfilter = gst_element_factory_make("capsfilter", "rate_ch_filter");
        GstCaps *caps = gst_caps_new_empty_simple("audio/x-raw");
        if (job->opts.sample_rate > 0) {
            gst_caps_set_simple(caps, "rate", G_TYPE_INT, job->opts.sample_rate, NULL);
        }
        if (job->opts.channels > 0) {
            gst_caps_set_simple(caps, "channels", G_TYPE_INT, job->opts.channels, NULL);
        }
        g_object_set(capsfilter, "caps", caps, NULL);
        gst_caps_unref(caps);

        gst_bin_add(GST_BIN(pipeline), capsfilter);
        if (!gst_element_link(resamp, capsfilter)) {
            *out_err = g_strdup("Error al aplicar frecuencia/canales seleccionados.");
            gst_object_unref(pipeline);
            g_free(base_name);
            g_free(out_path);
            return FALSE;
        }
        tail_upstream = capsfilter;
    }

    if (!build_encoder_tail(pipeline, tail_upstream, &job->opts, out_err)) {
        gst_object_unref(pipeline);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    GstElement *last_el = gst_bin_get_by_name(GST_BIN(pipeline), "mux");
    if (last_el == NULL) {
        last_el = gst_bin_get_by_name(GST_BIN(pipeline), "enc");
    }
    gboolean linked_sink = (last_el != NULL) && gst_element_link(last_el, sink);
    if (last_el != NULL) gst_object_unref(last_el);

    if (!linked_sink) {
        *out_err = g_strdup("No se pudo conectar el codificador con el archivo de salida.");
        gst_object_unref(pipeline);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        *out_err = g_strdup("GStreamer no pudo iniciar la codificación del archivo.");
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_object_unref(pipeline);
        g_free(base_name);
        g_free(out_path);
        return FALSE;
    }

    GstBus *bus = gst_element_get_bus(pipeline);
    gboolean ok = FALSE;

    while (TRUE) {
        if (is_job_cancelled(job)) {
            break;
        }

        GstMessage *msg = gst_bus_timed_pop_filtered(
            bus, 100 * GST_MSECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);

        if (msg != NULL) {
            if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
                ok = TRUE;
                gst_message_unref(msg);
                break;
            } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
                GError *err = NULL;
                gchar *dbg = NULL;
                gst_message_parse_error(msg, &err, &dbg);
                *out_err = g_strdup(err ? err->message : "Error durante la transcodificación.");
                g_clear_error(&err);
                g_free(dbg);
                gst_message_unref(msg);
                break;
            }
        }

        gint64 pos = 0, dur = 0;
        gdouble file_frac = 0.0;
        if (gst_element_query_position(pipeline, GST_FORMAT_TIME, &pos) &&
            gst_element_query_duration(pipeline, GST_FORMAT_TIME, &dur) && dur > 0) {
            file_frac = CLAMP((gdouble)pos / (gdouble)dur, 0.0, 1.0);
        }

        gdouble overall = ((gdouble)file_idx + file_frac) / (gdouble)total_files;
        gchar *status = g_strdup_printf("Convirtiendo (%d/%d): %s",
                                        file_idx + 1, total_files, base_name);
        post_progress(job, overall, status);
        g_free(status);
    }

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(bus);
    gst_object_unref(pipeline);

    if (ok) {
        /* Copiar metadatos del archivo original al archivo convertido */
        AudioTags tags = {0};
        tagger_read(in_path, &tags);
        if (tags.title == NULL) {
            gchar *clean_title = g_strdup(base_name);
            gchar *dot = strrchr(clean_title, '.');
            if (dot != NULL) *dot = '\0';
            tags.title = clean_title;
        }
        tagger_write(out_path, &tags, NULL);
        audio_tags_clear(&tags);
    } else {
        g_unlink(out_path);
    }

    g_free(base_name);
    g_free(out_path);
    return ok;
}

static gint compare_paths(gconstpointer a, gconstpointer b)
{
    return g_utf8_collate((const gchar *)a, (const gchar *)b);
}

static gpointer worker_thread_func(gpointer data)
{
    TranscodeJob *job = (TranscodeJob *)data;
    GList *files = NULL;

    if (job->opts.is_full_album) {
        GDir *dir = g_dir_open(job->opts.source_path, 0, NULL);
        if (dir == NULL) {
            post_finished(job, FALSE, FALSE, 0, "No se pudo abrir la carpeta del álbum.");
            return NULL;
        }
        const gchar *entry = NULL;
        while ((entry = g_dir_read_name(dir)) != NULL) {
            if (is_supported_input_audio(entry)) {
                files = g_list_prepend(files, g_build_filename(job->opts.source_path, entry, NULL));
            }
        }
        g_dir_close(dir);
        files = g_list_sort(files, compare_paths);
    } else if (job->opts.source_path != NULL &&
               g_file_test(job->opts.source_path, G_FILE_TEST_IS_REGULAR)) {
        files = g_list_prepend(files, g_strdup(job->opts.source_path));
    }

    gint total = (gint)g_list_length(files);
    if (total == 0) {
        post_finished(job, FALSE, FALSE, 0, "No se encontraron pistas de audio compatibles para convertir.");
        return NULL;
    }

    gint converted = 0;
    gint idx = 0;
    gchar *err_msg = NULL;
    gboolean all_ok = TRUE;

    for (GList *l = files; l != NULL; l = l->next) {
        if (is_job_cancelled(job)) {
            all_ok = FALSE;
            break;
        }
        const gchar *in_path = (const gchar *)l->data;
        if (convert_single_file(job, in_path, idx, total, &err_msg)) {
            converted++;
        } else {
            all_ok = FALSE;
            break;
        }
        idx++;
    }

    g_list_free_full(files, g_free);

    gboolean cancelled = is_job_cancelled(job);
    if (all_ok && !cancelled) {
        post_progress(job, 1.0, "Conversión finalizada.");
    }
    post_finished(job, all_ok && !cancelled, cancelled, converted, err_msg);
    g_free(err_msg);
    return NULL;
}

TranscodeJob *transcoder_start(const TranscodeOptions *opts,
                               const TranscodeCallbacks *callbacks,
                               gpointer user_data)
{
    if (opts == NULL) return NULL;
    if (!gst_is_initialized()) {
        gst_init(NULL, NULL);
    }

    TranscodeJob *job = g_new0(TranscodeJob, 1);
    g_mutex_init(&job->lock);
    job->opts.source_path   = g_strdup(opts->source_path);
    job->opts.is_full_album = opts->is_full_album;
    job->opts.format        = opts->format;
    job->opts.quality_index = opts->quality_index;
    job->opts.sample_rate   = opts->sample_rate;
    job->opts.channels      = opts->channels;
    job->opts.output_dir    = g_strdup(opts->output_dir);

    if (callbacks != NULL) {
        job->callbacks = *callbacks;
    }
    job->user_data = user_data;

    job->thread = g_thread_new("hifi_transcoder", worker_thread_func, job);
    return job;
}

void transcoder_job_cancel(TranscodeJob *job)
{
    if (job == NULL) return;
    g_mutex_lock(&job->lock);
    job->cancelled = TRUE;
    g_mutex_unlock(&job->lock);
}

void transcoder_job_free(TranscodeJob *job)
{
    if (job == NULL) return;
    if (job->thread != NULL) {
        g_thread_join(job->thread);
        job->thread = NULL;
    }
    transcode_options_clear(&job->opts);
    g_mutex_clear(&job->lock);
    g_free(job);
}
