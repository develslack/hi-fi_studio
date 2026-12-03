#include "ui/file_browser_pane.h"
#include <string.h>

enum {
    DIR_COL_ICON = 0,
    DIR_COL_NAME,
    DIR_COL_PATH,
    DIR_NUM_COLS
};

static gint compare_strings(gconstpointer a, gconstpointer b)
{
    return g_utf8_collate((const gchar *)a, (const gchar *)b);
}

static void populate_directory(FileBrowserPane *fb, const gchar *dir_path)
{
    if (dir_path == NULL || !g_file_test(dir_path, G_FILE_TEST_IS_DIR)) {
        return;
    }

    g_free(fb->current_dir);
    fb->current_dir = g_strdup(dir_path);
    gtk_label_set_text(GTK_LABEL(fb->path_label), dir_path);
    gtk_widget_set_tooltip_text(fb->path_label, dir_path);

    gtk_list_store_clear(fb->dir_store);

    gchar *parent = g_path_get_dirname(dir_path);
    if (parent != NULL && g_strcmp0(parent, dir_path) != 0) {
        GtkTreeIter iter;
        gtk_list_store_append(fb->dir_store, &iter);
        gtk_list_store_set(fb->dir_store, &iter,
                           DIR_COL_ICON, "go-up",
                           DIR_COL_NAME, ".. (Subir nivel)",
                           DIR_COL_PATH, parent,
                           -1);
    }
    g_free(parent);

    GDir *dir = g_dir_open(dir_path, 0, NULL);
    if (dir == NULL) {
        return;
    }

    GList *subdirs = NULL;
    const gchar *entry = NULL;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (entry[0] == '.') continue;
        gchar *full = g_build_filename(dir_path, entry, NULL);
        if (g_file_test(full, G_FILE_TEST_IS_DIR)) {
            subdirs = g_list_prepend(subdirs, g_strdup(entry));
        }
        g_free(full);
    }
    g_dir_close(dir);

    subdirs = g_list_sort(subdirs, compare_strings);
    for (GList *l = subdirs; l != NULL; l = l->next) {
        gchar *name = (gchar *)l->data;
        gchar *full = g_build_filename(dir_path, name, NULL);
        GtkTreeIter iter;
        gtk_list_store_append(fb->dir_store, &iter);
        gtk_list_store_set(fb->dir_store, &iter,
                           DIR_COL_ICON, "folder-music",
                           DIR_COL_NAME, name,
                           DIR_COL_PATH, full,
                           -1);
        g_free(full);
        g_free(name);
    }
    g_list_free(subdirs);
}

static void on_read_cd_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    FileBrowserPane *fb = (FileBrowserPane *)data;
    if (fb->on_read_cd != NULL) {
        fb->on_read_cd(fb->user_data);
    }
}

static void on_places_open_location(GtkPlacesSidebar *sidebar, GFile *location,
                                    GtkPlacesOpenFlags flags, gpointer data)
{
    (void)sidebar;
    (void)flags;
    FileBrowserPane *fb = (FileBrowserPane *)data;

    gchar *uri = g_file_get_uri(location);
    if (uri != NULL && g_str_has_prefix(uri, "cdda://")) {
        g_free(uri);
        if (fb->on_read_cd != NULL) {
            fb->on_read_cd(fb->user_data);
        }
        return;
    }
    g_free(uri);

    gchar *path = g_file_get_path(location);
    if (path != NULL) {
        populate_directory(fb, path);
        if (fb->on_folder_selected != NULL) {
            fb->on_folder_selected(path, fb->user_data);
        }
        g_free(path);
    }
}

static void on_dir_row_activated(GtkTreeView *tv, GtkTreePath *path,
                                 GtkTreeViewColumn *col, gpointer data)
{
    (void)col;
    FileBrowserPane *fb = (FileBrowserPane *)data;
    GtkTreeModel *model = gtk_tree_view_get_model(tv);
    GtkTreeIter iter;

    if (gtk_tree_model_get_iter(model, &iter, path)) {
        gchar *target_path = NULL;
        gtk_tree_model_get(model, &iter, DIR_COL_PATH, &target_path, -1);
        if (target_path != NULL) {
            populate_directory(fb, target_path);
            if (fb->on_folder_selected != NULL) {
                fb->on_folder_selected(target_path, fb->user_data);
            }
            g_free(target_path);
        }
    }
}

static void on_dir_selection_changed(GtkTreeSelection *sel, gpointer data)
{
    FileBrowserPane *fb = (FileBrowserPane *)data;
    GtkTreeModel *model = NULL;
    GtkTreeIter iter;

    if (gtk_tree_selection_get_selected(sel, &model, &iter)) {
        gchar *name = NULL;
        gchar *target_path = NULL;
        gtk_tree_model_get(model, &iter,
                           DIR_COL_NAME, &name,
                           DIR_COL_PATH, &target_path,
                           -1);
        if (target_path != NULL && name != NULL && !g_str_has_prefix(name, "..")) {
            if (fb->on_folder_selected != NULL) {
                fb->on_folder_selected(target_path, fb->user_data);
            }
        }
        g_free(name);
        g_free(target_path);
    }
}

FileBrowserPane *file_browser_pane_create(const gchar *initial_dir,
                                          FolderSelectedCb on_folder_selected,
                                          ReadAudioCdCb on_read_cd,
                                          gpointer user_data)
{
    FileBrowserPane *fb = g_new0(FileBrowserPane, 1);
    fb->on_folder_selected = on_folder_selected;
    fb->on_read_cd = on_read_cd;
    fb->user_data = user_data;

    fb->container = gtk_paned_new(GTK_ORIENTATION_VERTICAL);

    fb->places_sidebar = gtk_places_sidebar_new();
    gtk_places_sidebar_set_show_desktop(GTK_PLACES_SIDEBAR(fb->places_sidebar), TRUE);
    gtk_places_sidebar_set_show_other_locations(GTK_PLACES_SIDEBAR(fb->places_sidebar), TRUE);
    gtk_places_sidebar_set_local_only(GTK_PLACES_SIDEBAR(fb->places_sidebar), FALSE);
    g_signal_connect(fb->places_sidebar, "open-location",
                     G_CALLBACK(on_places_open_location), fb);

    GtkWidget *dir_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    fb->cd_button = gtk_button_new_with_label("Leer CD de Audio");
    gtk_button_set_image(GTK_BUTTON(fb->cd_button),
                         gtk_image_new_from_icon_name("media-optical", GTK_ICON_SIZE_BUTTON));
    gtk_button_set_always_show_image(GTK_BUTTON(fb->cd_button), TRUE);
    gtk_widget_set_margin_start(fb->cd_button, 6);
    gtk_widget_set_margin_end(fb->cd_button, 6);
    gtk_widget_set_margin_top(fb->cd_button, 4);
    g_signal_connect(fb->cd_button, "clicked", G_CALLBACK(on_read_cd_clicked), fb);
    gtk_box_pack_start(GTK_BOX(dir_box), fb->cd_button, FALSE, FALSE, 0);

    fb->path_label = gtk_label_new("");
    gtk_widget_set_halign(fb->path_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(fb->path_label), PANGO_ELLIPSIZE_START);
    gtk_widget_set_margin_start(fb->path_label, 6);
    gtk_widget_set_margin_end(fb->path_label, 6);
    gtk_box_pack_start(GTK_BOX(dir_box), fb->path_label, FALSE, FALSE, 0);

    fb->dir_store = gtk_list_store_new(DIR_NUM_COLS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    fb->dir_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(fb->dir_store));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(fb->dir_tree), FALSE);

    GtkTreeViewColumn *col = gtk_tree_view_column_new();
    GtkCellRenderer *icon_r = gtk_cell_renderer_pixbuf_new();
    GtkCellRenderer *text_r = gtk_cell_renderer_text_new();
    g_object_set(text_r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_column_pack_start(col, icon_r, FALSE);
    gtk_tree_view_column_add_attribute(col, icon_r, "icon-name", DIR_COL_ICON);
    gtk_tree_view_column_pack_start(col, text_r, TRUE);
    gtk_tree_view_column_add_attribute(col, text_r, "text", DIR_COL_NAME);
    gtk_tree_view_append_column(GTK_TREE_VIEW(fb->dir_tree), col);

    g_signal_connect(fb->dir_tree, "row-activated", G_CALLBACK(on_dir_row_activated), fb);
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(fb->dir_tree));
    g_signal_connect(sel, "changed", G_CALLBACK(on_dir_selection_changed), fb);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroll), fb->dir_tree);
    gtk_box_pack_start(GTK_BOX(dir_box), scroll, TRUE, TRUE, 0);

    gtk_paned_pack1(GTK_PANED(fb->container), fb->places_sidebar, FALSE, FALSE);
    gtk_paned_pack2(GTK_PANED(fb->container), dir_box, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(fb->container), 240);

    const gchar *start_dir = initial_dir;
    if (start_dir == NULL || !g_file_test(start_dir, G_FILE_TEST_IS_DIR)) {
        start_dir = g_get_user_special_dir(G_USER_DIRECTORY_MUSIC);
    }
    if (start_dir == NULL || !g_file_test(start_dir, G_FILE_TEST_IS_DIR)) {
        start_dir = g_get_home_dir();
    }
    populate_directory(fb, start_dir);

    return fb;
}

void file_browser_pane_open_dir(FileBrowserPane *fb, const gchar *dir_path)
{
    if (fb != NULL && dir_path != NULL) {
        populate_directory(fb, dir_path);
    }
}

void file_browser_pane_free(FileBrowserPane *fb)
{
    if (fb != NULL) {
        if (fb->dir_store != NULL) g_object_unref(fb->dir_store);
        g_free(fb->current_dir);
        g_free(fb);
    }
}
