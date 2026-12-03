#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <gtk/gtk.h>
#include "core/app_settings.h"
#include "core/audio_engine.h"
#include "core/mpris_service.h"
#include "core/playlist_manager.h"
#include "ui/menu_toolbar.h"
#include "ui/file_browser_pane.h"
#include "ui/track_list.h"
#include "ui/tag_editor_pane.h"
#include "ui/cover_pane.h"
#include "ui/equalizer_dialog.h"

typedef struct {
    GtkWidget *window;
    GtkWidget *outer_paned;
    GtkWidget *inner_paned;
    AppSettings *settings;
    AudioEngine *audio_engine;
    MprisService *mpris_service;
    PlaylistManager *playlist_manager;
    MenuToolbar *menu_toolbar;
    FileBrowserPane *file_browser;
    TrackList *track_list;
    TagEditorPane *tag_editor;
    CoverPane *cover_pane;
    EqualizerDialog *equalizer_dialog;

    /* Estado de navegación, cola, historial y modos de reproducción */
    GMutex nav_mutex;
    GPtrArray *nav_paths;
    gint nav_current_index;
    GPtrArray *queue_paths;
    GPtrArray *history_paths;
    gboolean queue_changed_in_bg;
    gboolean shuffle_enabled;
    RepeatMode repeat_mode;
} MainWindow;

MainWindow *main_window_create(GtkApplication *app);
void main_window_show(MainWindow *mw);

#endif /* MAIN_WINDOW_H */
