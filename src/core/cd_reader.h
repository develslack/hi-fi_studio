#ifndef CD_READER_H
#define CD_READER_H

#include <glib.h>

typedef struct {
    gint   track_num;
    gint   duration_sec;
    gchar *uri;       /* Ej. "cdda://1" */
    gchar *title;     /* Ej. "Pista de Audio 01" */
} CdTrackEntry;

void       cd_track_entry_free(CdTrackEntry *entry);
GPtrArray *cd_reader_scan(const gchar *device_path, GError **error);

#endif /* CD_READER_H */
