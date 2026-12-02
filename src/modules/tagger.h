#ifndef TAGGER_H
#define TAGGER_H

#include <glib.h>

typedef struct {
    gchar *title;
    gchar *artist;
    gchar *album;
    gchar *genre;
    gint   track_num;
    gint   year;
    gint   duration_sec;
} AudioTags;

void     audio_tags_clear(AudioTags *tags);
gboolean tagger_read(const gchar *file_path, AudioTags *out_tags);
gboolean tagger_write(const gchar *file_path, const AudioTags *tags, gchar **error_msg);

#endif /* TAGGER_H */
