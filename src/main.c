#include <gtk/gtk.h>
#include "ui/main_window.h"

static void on_app_activate(GtkApplication *app, gpointer user_data)
{
    (void)user_data;

    GtkWindow *existing = gtk_application_get_active_window(app);
    if (existing != NULL) {
        gtk_window_present(existing);
        return;
    }

    MainWindow *win = main_window_create(app);
    main_window_show(win);
}

int main(int argc, char **argv)
{
    GtkApplication *app = gtk_application_new("org.hifistudio.player", G_APPLICATION_FLAGS_NONE);
    g_signal_connect(app, "activate", G_CALLBACK(on_app_activate), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);

    return status;
}
