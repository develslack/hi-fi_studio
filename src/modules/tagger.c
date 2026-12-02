#include "modules/tagger.h"
#include <glib/gstdio.h>
#include <tag_c.h>
#include <unistd.h>

void audio_tags_clear(AudioTags *tags)
{
    if (tags == NULL) return;
    g_clear_pointer(&tags->title,  g_free);
    g_clear_pointer(&tags->artist, g_free);
    g_clear_pointer(&tags->album,  g_free);
    g_clear_pointer(&tags->genre,  g_free);
    tags->track_num    = 0;
    tags->year         = 0;
    tags->duration_sec = 0;
}

static gchar *dup_non_empty(const char *str)
{
    if (str == NULL || *str == '\0') {
        return NULL;
    }
    gchar *copy = g_strdup(str);
    g_strstrip(copy);
    if (*copy == '\0') {
        g_free(copy);
        return NULL;
    }
    return copy;
}

gboolean tagger_read(const gchar *file_path, AudioTags *out_tags)
{
    if (file_path == NULL || out_tags == NULL) {
        return FALSE;
    }

    audio_tags_clear(out_tags);
    taglib_set_strings_unicode(TRUE);

    TagLib_File *file = taglib_file_new(file_path);
    if (file == NULL) {
        return FALSE;
    }

    if (!taglib_file_is_valid(file)) {
        taglib_file_free(file);
        return FALSE;
    }

    TagLib_Tag *tag = taglib_file_tag(file);
    if (tag != NULL) {
        out_tags->title     = dup_non_empty(taglib_tag_title(tag));
        out_tags->artist    = dup_non_empty(taglib_tag_artist(tag));
        out_tags->album     = dup_non_empty(taglib_tag_album(tag));
        out_tags->genre     = dup_non_empty(taglib_tag_genre(tag));
        out_tags->track_num = (gint)taglib_tag_track(tag);
        out_tags->year      = (gint)taglib_tag_year(tag);
    }

    const TagLib_AudioProperties *props = taglib_file_audioproperties(file);
    if (props != NULL) {
        out_tags->duration_sec = taglib_audioproperties_length(props);
    }

    taglib_tag_free_strings();
    taglib_file_free(file);
    return TRUE;
}

gboolean tagger_write(const gchar *file_path, const AudioTags *tags, gchar **error_msg)
{
    if (file_path == NULL || *file_path == '\0' || tags == NULL) {
        if (error_msg != NULL) {
            *error_msg = g_strdup("No hay un archivo válido seleccionado.");
        }
        return FALSE;
    }

    if (g_access(file_path, W_OK) != 0) {
        if (error_msg != NULL) {
            *error_msg = g_strdup("El archivo es de solo lectura o no tienes permisos de escritura.");
        }
        return FALSE;
    }

    taglib_set_strings_unicode(TRUE);

    TagLib_File *file = taglib_file_new(file_path);
    if (file == NULL || !taglib_file_is_valid(file)) {
        if (file != NULL) taglib_file_free(file);
        if (error_msg != NULL) {
            *error_msg = g_strdup("No se pudo abrir el archivo o su formato no soporta etiquetas.");
        }
        return FALSE;
    }

    TagLib_Tag *tag = taglib_file_tag(file);
    if (tag == NULL) {
        taglib_file_free(file);
        if (error_msg != NULL) {
            *error_msg = g_strdup("El archivo no expone un bloque de etiquetas editable.");
        }
        return FALSE;
    }

    taglib_tag_set_title(tag,  tags->title  ? tags->title  : "");
    taglib_tag_set_artist(tag, tags->artist ? tags->artist : "");
    taglib_tag_set_album(tag,  tags->album  ? tags->album  : "");
    taglib_tag_set_genre(tag,  tags->genre  ? tags->genre  : "");
    taglib_tag_set_track(tag,  tags->track_num > 0 ? (unsigned int)tags->track_num : 0U);
    taglib_tag_set_year(tag,   tags->year > 0      ? (unsigned int)tags->year      : 0U);

    gboolean ok = taglib_file_save(file) ? TRUE : FALSE;
    taglib_tag_free_strings();
    taglib_file_free(file);

    if (!ok && error_msg != NULL) {
        *error_msg = g_strdup("TagLib no pudo guardar los cambios en el archivo.");
    }

    return ok;
}
