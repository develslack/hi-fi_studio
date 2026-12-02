#include "ui/menu_toolbar.h"

static void on_menu_open_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    MenuToolbar *mt = (MenuToolbar *)data;
    if (mt->callbacks.on_open_files) mt->callbacks.on_open_files(mt->user_data);
}

static void on_tool_open_clicked(GtkToolButton *btn, gpointer data)
{
    (void)btn;
    MenuToolbar *mt = (MenuToolbar *)data;
    if (mt->callbacks.on_open_files) mt->callbacks.on_open_files(mt->user_data);
}

static void on_menu_quit_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    MenuToolbar *mt = (MenuToolbar *)data;
    if (mt->callbacks.on_quit) mt->callbacks.on_quit(mt->user_data);
}

static void on_menu_converter_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    MenuToolbar *mt = (MenuToolbar *)data;
    if (mt->callbacks.on_open_converter) mt->callbacks.on_open_converter(mt->user_data);
}

static void on_search_toggled(GtkToggleToolButton *btn, gpointer data)
{
    MenuToolbar *mt = (MenuToolbar *)data;
    gboolean active = gtk_toggle_tool_button_get_active(btn);
    if (mt->callbacks.on_toggle_search) mt->callbacks.on_toggle_search(active, mt->user_data);
}

static void on_tag_editor_toggled(GtkToggleToolButton *btn, gpointer data)
{
    MenuToolbar *mt = (MenuToolbar *)data;
    gboolean active = gtk_toggle_tool_button_get_active(btn);
    if (mt->callbacks.on_toggle_tag_editor) mt->callbacks.on_toggle_tag_editor(active, mt->user_data);
}

static GtkToolItem *create_tool_button(const gchar *icon_name, const gchar *label,
                                       GCallback cb, gpointer data)
{
    GtkToolItem *item = gtk_tool_button_new(NULL, label);
    gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(item), icon_name);
    gtk_tool_item_set_tooltip_text(item, label);
    gtk_tool_item_set_is_important(item, TRUE);
    if (cb != NULL) {
        g_signal_connect(item, "clicked", cb, data);
    }
    return item;
}

static GtkWidget *build_menu_bar(MenuToolbar *mt)
{
    GtkWidget *menubar = gtk_menu_bar_new();

    GtkWidget *file_item = gtk_menu_item_new_with_mnemonic("_Archivo");
    GtkWidget *file_menu = gtk_menu_new();
    GtkWidget *open_item = gtk_menu_item_new_with_mnemonic("_Abrir archivos...");
    GtkWidget *quit_item = gtk_menu_item_new_with_mnemonic("_Salir");
    g_signal_connect(open_item, "activate", G_CALLBACK(on_menu_open_activate), mt);
    g_signal_connect(quit_item, "activate", G_CALLBACK(on_menu_quit_activate), mt);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), open_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), quit_item);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(file_item), file_menu);

    GtkWidget *edit_item = gtk_menu_item_new_with_mnemonic("_Editar");
    GtkWidget *edit_menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(edit_menu), gtk_menu_item_new_with_mnemonic("_Cortar"));
    gtk_menu_shell_append(GTK_MENU_SHELL(edit_menu), gtk_menu_item_new_with_mnemonic("C_opiar"));
    gtk_menu_shell_append(GTK_MENU_SHELL(edit_menu), gtk_menu_item_new_with_mnemonic("_Pegar"));
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(edit_item), edit_menu);

    GtkWidget *view_item = gtk_menu_item_new_with_mnemonic("_Ver");
    GtkWidget *view_menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(view_menu), gtk_menu_item_new_with_label("Restaurar vista"));
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(view_item), view_menu);

    GtkWidget *player_item = gtk_menu_item_new_with_mnemonic("_Reproductor");
    GtkWidget *player_menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(player_menu), gtk_menu_item_new_with_label("Reproducir / Pausar"));
    gtk_menu_shell_append(GTK_MENU_SHELL(player_menu), gtk_menu_item_new_with_label("Detener"));
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(player_item), player_menu);

    GtkWidget *tagger_item = gtk_menu_item_new_with_mnemonic("E_tiquetador");
    GtkWidget *tagger_menu = gtk_menu_new();
    GtkWidget *conv_item = gtk_menu_item_new_with_label("Extractor / Conversor de pistas...");
    g_signal_connect(conv_item, "activate", G_CALLBACK(on_menu_converter_activate), mt);
    gtk_menu_shell_append(GTK_MENU_SHELL(tagger_menu), gtk_menu_item_new_with_label("Guardar etiquetas"));
    gtk_menu_shell_append(GTK_MENU_SHELL(tagger_menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(tagger_menu), conv_item);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(tagger_item), tagger_menu);

    GtkWidget *prefs_item = gtk_menu_item_new_with_mnemonic("_Preferencias");
    GtkWidget *prefs_menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(prefs_menu), gtk_menu_item_new_with_label("Configurar HI-FI Studio..."));
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(prefs_item), prefs_menu);

    GtkWidget *help_item = gtk_menu_item_new_with_mnemonic("A_yuda");
    GtkWidget *help_menu = gtk_menu_new();
    gtk_menu_shell_append(GTK_MENU_SHELL(help_menu), gtk_menu_item_new_with_label("Acerca de HI-FI Studio"));
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(help_item), help_menu);

    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), file_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), edit_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), view_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), player_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), tagger_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), prefs_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), help_item);

    return menubar;
}

static GtkWidget *build_toolbar(MenuToolbar *mt)
{
    GtkWidget *tb = gtk_toolbar_new();
    gtk_toolbar_set_style(GTK_TOOLBAR(tb), GTK_TOOLBAR_BOTH_HORIZ);
    gtk_toolbar_set_icon_size(GTK_TOOLBAR(tb), GTK_ICON_SIZE_SMALL_TOOLBAR);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("document-new", "Nueva", NULL, mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("document-open", "Abrir...", G_CALLBACK(on_tool_open_clicked), mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("document-save", "Guardar", NULL, mt), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), gtk_separator_tool_item_new(), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-cut", "Cortar", NULL, mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-copy", "Copiar", NULL, mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-paste", "Pegar", NULL, mt), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), gtk_separator_tool_item_new(), -1);

    GtkToolItem *search_toggle = gtk_toggle_tool_button_new();
    gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(search_toggle), "edit-find");
    gtk_tool_button_set_label(GTK_TOOL_BUTTON(search_toggle), "Mostrar barra de búsquedas");
    gtk_tool_item_set_is_important(search_toggle, TRUE);
    gtk_toggle_tool_button_set_active(GTK_TOGGLE_TOOL_BUTTON(search_toggle), TRUE);
    g_signal_connect(search_toggle, "toggled", G_CALLBACK(on_search_toggled), mt);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), search_toggle, -1);
    mt->toggle_search_btn = GTK_WIDGET(search_toggle);

    GtkToolItem *tag_toggle = gtk_toggle_tool_button_new();
    gtk_tool_button_set_icon_name(GTK_TOOL_BUTTON(tag_toggle), "document-properties");
    gtk_tool_button_set_label(GTK_TOOL_BUTTON(tag_toggle), "Mostrar el editor de etiquetas");
    gtk_tool_item_set_is_important(tag_toggle, TRUE);
    gtk_toggle_tool_button_set_active(GTK_TOGGLE_TOOL_BUTTON(tag_toggle), FALSE);
    g_signal_connect(tag_toggle, "toggled", G_CALLBACK(on_tag_editor_toggled), mt);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), tag_toggle, -1);
    mt->toggle_tag_editor_btn = GTK_WIDGET(tag_toggle);

    return tb;
}

MenuToolbar *menu_toolbar_create(const MenuToolbarCallbacks *callbacks, gpointer user_data)
{
    MenuToolbar *mt = g_new0(MenuToolbar, 1);
    if (callbacks != NULL) {
        mt->callbacks = *callbacks;
    }
    mt->user_data = user_data;

    mt->container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    mt->menu_bar = build_menu_bar(mt);
    mt->toolbar = build_toolbar(mt);

    gtk_box_pack_start(GTK_BOX(mt->container), mt->menu_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mt->container), mt->toolbar, FALSE, FALSE, 0);

    return mt;
}

void menu_toolbar_free(MenuToolbar *mt)
{
    g_free(mt);
}
