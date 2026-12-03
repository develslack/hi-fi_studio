#ifndef FILE_BROWSER_PANE_H
#define FILE_BROWSER_PANE_H

#include <gtk/gtk.h>

typedef void (*FolderSelectedCb)(const gchar *dir_path, gpointer user_data);
typedef void (*ReadAudioCdCb)(gpointer user_data);

typedef struct {
    GtkWidget *container;
    GtkWidget *places_sidebar;
    GtkWidget *cd_button;
    GtkWidget *path_label;
    GtkWidget *dir_tree;
    GtkListStore *dir_store;
    gchar *current_dir;
    FolderSelectedCb on_folder_selected;
    ReadAudioCdCb on_read_cd;
    gpointer user_data;
} FileBrowserPane;

FileBrowserPane *file_browser_pane_create(const gchar *initial_dir,
                                          FolderSelectedCb on_folder_selected,
                                          ReadAudioCdCb on_read_cd,
                                          gpointer user_data);
void file_browser_pane_open_dir(FileBrowserPane *fb, const gchar *dir_path);
void file_browser_pane_free(FileBrowserPane *fb);

#endif /* FILE_BROWSER_PANE_H */
