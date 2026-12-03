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

TranscodeInputItem *transcode_input_item_new(const gchar *source_uri, const gchar *title,
                                             const gchar *artist, const gchar *album,
                                             const gchar *genre, gint track_num, gint year)
{
    TranscodeInputItem *item = g_new0(TranscodeInputItem, 1);
    item->source_uri = g_strdup(source_uri ? source_uri : "");
    item->title      = g_strdup(title ? title : "");
    item->artist     = g_strdup(artist ? artist : "");
    item->album      = g_strdup(album ? album : "");
    item->genre      = g_strdup(genre ? genre : "");
    item->track_num  = track_num;
    item->year       = year;
    return item;
}

void transcode_input_item_free(TranscodeInputItem *item)
{
    if (item != NULL) {
        g_free(item->source_uri);
        g_free(item->title);
        g_free(item->artist);
        g_free(item->album);
        g_free(item->genre);
        g_free(item);
    }
}

void transcode_options_clear(TranscodeOptions *opts)
{
    if (opts == NULL) return;
    g_clear_pointer(&opts->source_path, g_free);
    g_clear_pointer(&opts->output_dir, g_free);
    if (opts->items != NULL) {
        g_ptr_array_unref(opts->items);
        opts->items = NULL;
    }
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

static gchar *sanitize_filename_part(const gchar *text)
{
    gchar *clean = g_strdup(text && *text ? text : "Pista");
    g_strstrip(clean);
    for (gchar *p = clean; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\' || *p == ':' || *p == '*' ||
            *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|') {
            *p = '-';
        }
    }
    return clean;
}

static gchar *build_output_filepath(const TranscodeInputItem *item,
                                    const gchar *out_dir, TranscodeFormat fmt)
{
    const gchar *ext = format_extension(fmt);
    gchar *base = NULL;

    if (g_str_has_prefix(item->source_uri, "cdda://")) {
        gchar *safe_title = sanitize_filename_part(item->title);
        if (item->track_num > 0) {
            base = g_strdup_printf("%02d - %s", item->track_num, safe_title);
        } else {
            base = g_strdup(safe_title);
        }
        g_free(safe_title);
    } else {
        base = g_path_get_basename(item->source_uri);
        gchar *dot = strrchr(base, '.');
        if (dot != NULL) *dot = '\0';
    }

    gchar *out_name = g_strdup_printf("%s.%s", base, ext);
    gchar *out_path = g_build_filename(out_dir, out_name, NULL);

    if (!g_str_has_prefix(item->source_uri, "cdda://") &&
        g_strcmp0(item->source_uri, out_path) == 0) {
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

    GstElement *enc = gst_element_factory_make("lamemp3enc", "enc");
    if (enc != NULL) {
        if (opts->quality_index == 3) {
            g_object_set(enc, "target", 0, "quality", 0.0f, NULL);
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

static gboolean convert_single_item(TranscodeJob *job, const TranscodeInputItem *item,
                                    gint file_idx, gint total_files, gchar **out_err)
{
    gboolean is_cd = g_str_has_prefix(item->source_uri, "cdda://");
    gchar *display_name = (item->title && *item->title)
                              ? g_strdup(item->title)
                              : g_path_get_basename(item->source_uri);
    gchar *out_path = build_output_filepath(item, job->opts.output_dir, job->opts.format);

    GError *uri_err = NULL;
    gchar *uri = is_cd ? g_strdup(item->source_uri)
                       : gst_filename_to_uri(item->source_uri, &uri_err);
    if (uri == NULL) {
        *out_err = g_strdup(uri_err ? uri_err->message : "URI inválida.");
        g_clear_error(&uri_err);
        g_free(display_name);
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
        g_free(display_name);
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
        g_free(display_name);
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
            g_free(display_name);
            g_free(out_path);
            return FALSE;
        }
        tail_upstream = capsfilter;
    }

    if (!build_encoder_tail(pipeline, tail_upstream, &job->opts, out_err)) {
        gst_object_unref(pipeline);
        g_free(display_name);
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
        g_free(display_name);
        g_free(out_path);
        return FALSE;
    }

    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        *out_err = g_strdup("GStreamer no pudo iniciar la codificación/extracción.");
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_object_unref(pipeline);
        g_free(display_name);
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
        gchar *status = g_strdup_printf("%s (%d/%d): %s",
                                        is_cd ? "Extrayendo" : "Convirtiendo",
                                        file_idx + 1, total_files, display_name);
        post_progress(job, overall, status);
        g_free(status);
    }

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(bus);
    gst_object_unref(pipeline);

    if (ok) {
        AudioTags tags = {0};
        if (!is_cd) {
            tagger_read(item->source_uri, &tags);
        }
        if (item->title && *item->title) {
            g_free(tags.title);
            tags.title = g_strdup(item->title);
        }
        if (item->artist && *item->artist) {
            g_free(tags.artist);
            tags.artist = g_strdup(item->artist);
        }
        if (item->album && *item->album) {
            g_free(tags.album);
            tags.album = g_strdup(item->album);
        }
        if (item->genre && *item->genre) {
            g_free(tags.genre);
            tags.genre = g_strdup(item->genre);
        }
        if (item->track_num > 0) tags.track_num = item->track_num;
        if (item->year > 0)      tags.year = item->year;

        tagger_write(out_path, &tags, NULL);
        audio_tags_clear(&tags);
    } else {
        g_unlink(out_path);
    }

    g_free(display_name);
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
    GPtrArray *work_items = g_ptr_array_new_with_free_func((GDestroyNotify)transcode_input_item_free);

    if (job->opts.items != NULL && job->opts.items->len > 0) {
        for (guint i = 0; i < job->opts.items->len; i++) {
            const TranscodeInputItem *src = g_ptr_array_index(job->opts.items, i);
            g_ptr_array_add(work_items, transcode_input_item_new(
                src->source_uri, src->title, src->artist, src->album,
                src->genre, src->track_num, src->year));
        }
    } else if (job->opts.is_full_album && job->opts.source_path != NULL) {
        GDir *dir = g_dir_open(job->opts.source_path, 0, NULL);
        if (dir == NULL) {
            g_ptr_array_unref(work_items);
            post_finished(job, FALSE, FALSE, 0, "No se pudo abrir la carpeta del álbum.");
            return NULL;
        }
        GList *files = NULL;
        const gchar *entry = NULL;
        while ((entry = g_dir_read_name(dir)) != NULL) {
            if (is_supported_input_audio(entry)) {
                files = g_list_prepend(files, g_build_filename(job->opts.source_path, entry, NULL));
            }
        }
        g_dir_close(dir);
        files = g_list_sort(files, compare_paths);
        for (GList *l = files; l != NULL; l = l->next) {
            g_ptr_array_add(work_items, transcode_input_item_new(
                (const gchar *)l->data, NULL, NULL, NULL, NULL, 0, 0));
        }
        g_list_free_full(files, g_free);
    } else if (job->opts.source_path != NULL && *job->opts.source_path != '\0') {
        g_ptr_array_add(work_items, transcode_input_item_new(
            job->opts.source_path, NULL, NULL, NULL, NULL, 0, 0));
    }

    gint total = (gint)work_items->len;
    if (total == 0) {
        g_ptr_array_unref(work_items);
        post_finished(job, FALSE, FALSE, 0, "No se encontraron pistas compatibles para convertir.");
        return NULL;
    }

    gint converted = 0;
    gchar *err_msg = NULL;
    gboolean all_ok = TRUE;

    for (gint idx = 0; idx < total; idx++) {
        if (is_job_cancelled(job)) {
            all_ok = FALSE;
            break;
        }
        const TranscodeInputItem *item = g_ptr_array_index(work_items, (guint)idx);
        if (convert_single_item(job, item, idx, total, &err_msg)) {
            converted++;
        } else {
            all_ok = FALSE;
            break;
        }
    }

    g_ptr_array_unref(work_items);

    gboolean cancelled = is_job_cancelled(job);
    if (all_ok && !cancelled) {
        post_progress(job, 1.0, "Proceso finalizado.");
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

    if (opts->items != NULL) {
        job->opts.items = g_ptr_array_new_with_free_func((GDestroyNotify)transcode_input_item_free);
        for (guint i = 0; i < opts->items->len; i++) {
            const TranscodeInputItem *src = g_ptr_array_index(opts->items, i);
            g_ptr_array_add(job->opts.items, transcode_input_item_new(
                src->source_uri, src->title, src->artist, src->album,
                src->genre, src->track_num, src->year));
        }
    }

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
