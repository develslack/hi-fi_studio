#ifndef MENU_TOOLBAR_H
#define MENU_TOOLBAR_H

#include <gtk/gtk.h>

typedef struct {
    void (*on_new_playlist)(gpointer user_data);
    void (*on_open_files)(gpointer user_data);
    void (*on_quit)(gpointer user_data);
    void (*on_edit_cut)(gpointer user_data);
    void (*on_edit_copy)(gpointer user_data);
    void (*on_edit_paste)(gpointer user_data);
    void (*on_restore_view)(gpointer user_data);
    void (*on_toggle_search)(gboolean visible, gpointer user_data);
    void (*on_toggle_tag_editor)(gboolean visible, gpointer user_data);
    void (*on_play_pause)(gpointer user_data);
    void (*on_stop)(gpointer user_data);
    void (*on_prev)(gpointer user_data);
    void (*on_next)(gpointer user_data);
    void (*on_open_converter)(gpointer user_data);
    void (*on_open_equalizer)(gpointer user_data);
    void (*on_open_preferences)(gpointer user_data);
    void (*on_open_help)(gpointer user_data);
    void (*on_open_about)(gpointer user_data);
} MenuToolbarCallbacks;

typedef struct {
    GtkWidget *container;
    GtkWidget *menu_bar;
    GtkWidget *toolbar;
    GtkWidget *toggle_search_btn;
    GtkWidget *toggle_tag_editor_btn;
    MenuToolbarCallbacks callbacks;
    gpointer user_data;
} MenuToolbar;

MenuToolbar *menu_toolbar_create(const MenuToolbarCallbacks *callbacks, gpointer user_data);
void menu_toolbar_free(MenuToolbar *mt);

#endif /* MENU_TOOLBAR_H */
