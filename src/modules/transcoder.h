#ifndef TRANSCODER_H
#define TRANSCODER_H

#include <glib.h>

typedef enum {
    TRANSCODE_FMT_FLAC = 0,
    TRANSCODE_FMT_MP3,
    TRANSCODE_FMT_OGG,
    TRANSCODE_FMT_WAV
} TranscodeFormat;

typedef struct {
    gchar *source_path;      /* Archivo individual o directorio de álbum */
    gboolean is_full_album;
    TranscodeFormat format;
    gint quality_index;      /* Índice seleccionado en el combo de calidad */
    gint sample_rate;        /* 0 = mantener original, o 44100, 48000, 96000 */
    gint channels;           /* 0 = mantener original, 1 = mono, 2 = estéreo */
    gchar *output_dir;
} TranscodeOptions;

typedef struct {
    void (*on_progress)(gdouble fraction, const gchar *status_text, gpointer user_data);
    void (*on_finished)(gboolean success, gboolean cancelled, gint converted_count,
                        const gchar *error_msg, gpointer user_data);
} TranscodeCallbacks;

typedef struct _TranscodeJob TranscodeJob;

TranscodeJob *transcoder_start(const TranscodeOptions *opts,
                               const TranscodeCallbacks *callbacks,
                               gpointer user_data);
void          transcoder_job_cancel(TranscodeJob *job);
void          transcoder_job_free(TranscodeJob *job);
void          transcode_options_clear(TranscodeOptions *opts);

#endif /* TRANSCODER_H */
