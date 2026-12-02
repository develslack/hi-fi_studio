#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <gtk/gtk.h>
#include "core/audio_engine.h"
#include "ui/menu_toolbar.h"
#include "ui/file_browser_pane.h"
#include "ui/track_list.h"
#include "ui/tag_editor_pane.h"
#include "ui/cover_pane.h"

typedef struct {
    GtkWidget *window;
    GtkWidget *outer_paned;
    GtkWidget *inner_paned;
    AudioEngine *audio_engine;
    MenuToolbar *menu_toolbar;
    FileBrowserPane *file_browser;
    TrackList *track_list;
    TagEditorPane *tag_editor;
    CoverPane *cover_pane;
} MainWindow;

MainWindow *main_window_create(GtkApplication *app);
void main_window_show(MainWindow *mw);

#endif /* MAIN_WINDOW_H */
