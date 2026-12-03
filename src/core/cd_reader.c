#include "cd_reader.h"
#include <gio/gio.h>
#include <gst/gst.h>

void cd_track_entry_free(CdTrackEntry *entry)
{
    if (entry != NULL) {
        g_free(entry->uri);
        g_free(entry->title);
        g_free(entry);
    }
}

typedef struct {
    const gchar *device_path;
} SourceSetupData;

static void on_source_setup(GstElement *decodebin, GstElement *source, gpointer user_data)
{
    (void)decodebin;
    SourceSetupData *ssd = (SourceSetupData *)user_data;
    if (ssd != NULL && ssd->device_path != NULL && *ssd->device_path != '\0') {
        if (g_object_class_find_property(G_OBJECT_GET_CLASS(source), "device") != NULL) {
            g_object_set(source, "device", ssd->device_path, NULL);
        }
    }
}

static gint query_single_cd_track_duration(const gchar *uri, const gchar *device_path)
{
    GstElement *pipeline = gst_pipeline_new("cd_single_dur");
    GstElement *dec      = gst_element_factory_make("uridecodebin", "dec");
    GstElement *sink     = gst_element_factory_make("fakesink", "sink");

    if (!pipeline || !dec || !sink) {
        if (pipeline) gst_object_unref(pipeline);
        if (dec)      gst_object_unref(dec);
        if (sink)     gst_object_unref(sink);
        return 0;
    }

    SourceSetupData ssd = { .device_path = device_path };
    g_object_set(dec, "uri", uri, NULL);
    g_signal_connect(dec, "source-setup", G_CALLBACK(on_source_setup), &ssd);

    gst_bin_add_many(GST_BIN(pipeline), dec, sink, NULL);

    gint sec = 0;
    GstStateChangeReturn ret = gst_element_set_state(pipeline, GST_STATE_PAUSED);
    if (ret != GST_STATE_CHANGE_FAILURE) {
        gst_element_get_state(pipeline, NULL, NULL, 3 * GST_SECOND);
        gint64 dur_ns = 0;
        if (gst_element_query_duration(pipeline, GST_FORMAT_TIME, &dur_ns) && dur_ns > 0) {
            sec = (gint)(dur_ns / GST_SECOND);
        }
    }

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);
    return sec;
}

static void append_toc_track_entry(GstTocEntry *entry, GPtrArray *tracks)
{
    gint64 start = 0, stop = 0;
    gst_toc_entry_get_start_stop_times(entry, &start, &stop);

    gint track_num = (gint)tracks->len + 1;
    CdTrackEntry *item = g_new0(CdTrackEntry, 1);
    item->track_num    = track_num;
    item->duration_sec = (stop > start) ? (gint)((stop - start) / GST_SECOND) : 0;
    item->uri          = g_strdup_printf("cdda://%d", track_num);
    item->title        = g_strdup_printf("Pista de Audio %02d", track_num);
    g_ptr_array_add(tracks, item);
}

static void collect_tracks_from_toc(GstToc *toc, GPtrArray *tracks)
{
    GList *entries = gst_toc_get_entries(toc);
    for (GList *l = entries; l != NULL; l = l->next) {
        GstTocEntry *entry = (GstTocEntry *)l->data;
        if (gst_toc_entry_get_entry_type(entry) == GST_TOC_ENTRY_TYPE_TRACK) {
            append_toc_track_entry(entry, tracks);
        } else {
            GList *sub = gst_toc_entry_get_sub_entries(entry);
            for (GList *s = sub; s != NULL; s = s->next) {
                GstTocEntry *sub_entry = (GstTocEntry *)s->data;
                if (gst_toc_entry_get_entry_type(sub_entry) == GST_TOC_ENTRY_TYPE_TRACK) {
                    append_toc_track_entry(sub_entry, tracks);
                }
            }
        }
    }
}

GPtrArray *cd_reader_scan(const gchar *device_path, GError **error)
{
    if (!gst_is_initialized()) {
        gst_init(NULL, NULL);
    }

    GstElement *pipeline = gst_pipeline_new("hifi_cd_probe");
    GstElement *dec      = gst_element_factory_make("uridecodebin", "dec");
    GstElement *sink     = gst_element_factory_make("fakesink", "sink");

    if (!pipeline || !dec || !sink) {
        if (pipeline) gst_object_unref(pipeline);
        if (dec)      gst_object_unref(dec);
        if (sink)     gst_object_unref(sink);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "No se pudo inicializar el subsistema GStreamer para lectura de CD.");
        return NULL;
    }

    SourceSetupData ssd = { .device_path = device_path };
    g_object_set(dec, "uri", "cdda://1", NULL);
    g_signal_connect(dec, "source-setup", G_CALLBACK(on_source_setup), &ssd);
    gst_bin_add_many(GST_BIN(pipeline), dec, sink, NULL);

    GstBus *bus = gst_element_get_bus(pipeline);

    GstStateChangeReturn ret = gst_element_set_state(pipeline, GST_STATE_PAUSED);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_object_unref(bus);
        gst_object_unref(pipeline);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                    "No se detectó ningún CD de audio en la unidad óptica (o falta gst-plugins-base/cdparanoia).");
        return NULL;
    }

    GPtrArray *tracks = g_ptr_array_new_with_free_func((GDestroyNotify)cd_track_entry_free);
    gboolean failed = FALSE;

    /* 1. Escuchar mensajes TOC y ASYNC_DONE en el bus (compatible con GStreamer 1.0+) */
    while (TRUE) {
        GstMessage *msg = gst_bus_timed_pop_filtered(
            bus, 5 * GST_SECOND,
            GST_MESSAGE_TOC | GST_MESSAGE_ASYNC_DONE | GST_MESSAGE_ERROR | GST_MESSAGE_EOS);

        if (msg == NULL) {
            break;
        }

        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_TOC) {
            GstToc *toc = NULL;
            gst_message_parse_toc(msg, &toc, NULL);
            if (toc != NULL) {
                if (tracks->len == 0) {
                    collect_tracks_from_toc(toc, tracks);
                }
                gst_toc_unref(toc);
            }
            gst_message_unref(msg);
        } else if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *gst_err = NULL;
            gchar *dbg = NULL;
            gst_message_parse_error(msg, &gst_err, &dbg);
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                        "%s", gst_err ? gst_err->message : "No hay ningún disco de audio insertado.");
            g_clear_error(&gst_err);
            g_free(dbg);
            gst_message_unref(msg);
            failed = TRUE;
            break;
        } else {
            gst_message_unref(msg);
            break;
        }
    }

    if (failed) {
        g_ptr_array_unref(tracks);
        gst_element_set_state(pipeline, GST_STATE_NULL);
        gst_object_unref(bus);
        gst_object_unref(pipeline);
        return NULL;
    }

    /* 2. Respaldo: consultar formato 'track' de cdparanoiasrc */
    if (tracks->len == 0) {
        GstFormat track_fmt = gst_format_get_by_nick("track");
        gint64 num_tracks = 0;
        if (track_fmt != GST_FORMAT_UNDEFINED &&
            gst_element_query_duration(pipeline, track_fmt, &num_tracks) &&
            num_tracks > 0 && num_tracks <= 99) {
            for (gint i = 1; i <= (gint)num_tracks; i++) {
                CdTrackEntry *item = g_new0(CdTrackEntry, 1);
                item->track_num    = i;
                item->uri          = g_strdup_printf("cdda://%d", i);
                item->title        = g_strdup_printf("Pista de Audio %02d", i);
                item->duration_sec = query_single_cd_track_duration(item->uri, device_path);
                g_ptr_array_add(tracks, item);
            }
        }
    }

    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(bus);
    gst_object_unref(pipeline);

    if (tracks->len == 0) {
        g_ptr_array_unref(tracks);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                    "No se encontraron pistas de audio en el disco.");
        return NULL;
    }

    return tracks;
}
