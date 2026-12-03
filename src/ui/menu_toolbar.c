#include "ui/menu_toolbar.h"

#define DEFINE_SIMPLE_CB(fn_name, widget_type, cb_field) \
    static void fn_name(widget_type *w, gpointer data) { \
        (void)w; \
        MenuToolbar *mt = (MenuToolbar *)data; \
        if (mt->callbacks.cb_field) mt->callbacks.cb_field(mt->user_data); \
    }

DEFINE_SIMPLE_CB(on_menu_new_pl,   GtkMenuItem, on_new_playlist)
DEFINE_SIMPLE_CB(on_tool_new_pl,   GtkToolButton, on_new_playlist)
DEFINE_SIMPLE_CB(on_menu_open,     GtkMenuItem, on_open_files)
DEFINE_SIMPLE_CB(on_tool_open,     GtkToolButton, on_open_files)
DEFINE_SIMPLE_CB(on_menu_quit,     GtkMenuItem, on_quit)
DEFINE_SIMPLE_CB(on_menu_cut,      GtkMenuItem, on_edit_cut)
DEFINE_SIMPLE_CB(on_tool_cut,      GtkToolButton, on_edit_cut)
DEFINE_SIMPLE_CB(on_menu_copy,     GtkMenuItem, on_edit_copy)
DEFINE_SIMPLE_CB(on_tool_copy,     GtkToolButton, on_edit_copy)
DEFINE_SIMPLE_CB(on_menu_paste,    GtkMenuItem, on_edit_paste)
DEFINE_SIMPLE_CB(on_tool_paste,    GtkToolButton, on_edit_paste)
DEFINE_SIMPLE_CB(on_menu_restore,  GtkMenuItem, on_restore_view)
DEFINE_SIMPLE_CB(on_menu_play_p,   GtkMenuItem, on_play_pause)
DEFINE_SIMPLE_CB(on_menu_stop,     GtkMenuItem, on_stop)
DEFINE_SIMPLE_CB(on_menu_prev,     GtkMenuItem, on_prev)
DEFINE_SIMPLE_CB(on_menu_next,     GtkMenuItem, on_next)
DEFINE_SIMPLE_CB(on_menu_conv,     GtkMenuItem, on_open_converter)
DEFINE_SIMPLE_CB(on_menu_eq,       GtkMenuItem, on_open_equalizer)
DEFINE_SIMPLE_CB(on_tool_eq,       GtkToolButton, on_open_equalizer)
DEFINE_SIMPLE_CB(on_menu_prefs,    GtkMenuItem, on_open_preferences)
DEFINE_SIMPLE_CB(on_menu_help,     GtkMenuItem, on_open_help)
DEFINE_SIMPLE_CB(on_menu_about,    GtkMenuItem, on_open_about)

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

static GtkWidget *append_menu_item(GtkWidget *menu, const gchar *label, GCallback cb, gpointer data)
{
    GtkWidget *item = gtk_menu_item_new_with_mnemonic(label);
    if (cb != NULL) {
        g_signal_connect(item, "activate", cb, data);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static GtkWidget *build_menu_bar(MenuToolbar *mt)
{
    GtkWidget *menubar = gtk_menu_bar_new();

    /* Archivo */
    GtkWidget *file_item = gtk_menu_item_new_with_mnemonic("_Archivo");
    GtkWidget *file_menu = gtk_menu_new();
    append_menu_item(file_menu, "_Nueva lista de reproducción...", G_CALLBACK(on_menu_new_pl), mt);
    append_menu_item(file_menu, "_Abrir carpeta de álbum...", G_CALLBACK(on_menu_open), mt);
    gtk_menu_shell_append(GTK_MENU_SHELL(file_menu), gtk_separator_menu_item_new());
    append_menu_item(file_menu, "_Salir", G_CALLBACK(on_menu_quit), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(file_item), file_menu);

    /* Editar */
    GtkWidget *edit_item = gtk_menu_item_new_with_mnemonic("_Editar");
    GtkWidget *edit_menu = gtk_menu_new();
    append_menu_item(edit_menu, "_Cortar", G_CALLBACK(on_menu_cut), mt);
    append_menu_item(edit_menu, "C_opiar", G_CALLBACK(on_menu_copy), mt);
    append_menu_item(edit_menu, "_Pegar",  G_CALLBACK(on_menu_paste), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(edit_item), edit_menu);

    /* Ver */
    GtkWidget *view_item = gtk_menu_item_new_with_mnemonic("_Ver");
    GtkWidget *view_menu = gtk_menu_new();
    append_menu_item(view_menu, "_Restaurar vista por defecto", G_CALLBACK(on_menu_restore), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(view_item), view_menu);

    /* Reproductor */
    GtkWidget *player_item = gtk_menu_item_new_with_mnemonic("_Reproductor");
    GtkWidget *player_menu = gtk_menu_new();
    append_menu_item(player_menu, "_Reproducir / Pausar", G_CALLBACK(on_menu_play_p), mt);
    append_menu_item(player_menu, "_Detener",            G_CALLBACK(on_menu_stop), mt);
    append_menu_item(player_menu, "Pista _anterior",     G_CALLBACK(on_menu_prev), mt);
    append_menu_item(player_menu, "Pista _siguiente",    G_CALLBACK(on_menu_next), mt);
    gtk_menu_shell_append(GTK_MENU_SHELL(player_menu), gtk_separator_menu_item_new());
    append_menu_item(player_menu, "_Ecualizador gráfico...", G_CALLBACK(on_menu_eq), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(player_item), player_menu);

    /* Etiquetador */
    GtkWidget *tagger_item = gtk_menu_item_new_with_mnemonic("E_tiquetador");
    GtkWidget *tagger_menu = gtk_menu_new();
    append_menu_item(tagger_menu, "Extractor / _Conversor de pistas...", G_CALLBACK(on_menu_conv), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(tagger_item), tagger_menu);

    /* Preferencias */
    GtkWidget *prefs_item = gtk_menu_item_new_with_mnemonic("_Preferencias");
    GtkWidget *prefs_menu = gtk_menu_new();
    append_menu_item(prefs_menu, "_Configurar HI-FI Studio...", G_CALLBACK(on_menu_prefs), mt);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(prefs_item), prefs_menu);

    /* Ayuda */
    GtkWidget *help_item = gtk_menu_item_new_with_mnemonic("A_yuda");
    GtkWidget *help_menu = gtk_menu_new();
    append_menu_item(help_menu, "_Manual y atajos de teclado (F1)...", G_CALLBACK(on_menu_help), mt);
    gtk_menu_shell_append(GTK_MENU_SHELL(help_menu), gtk_separator_menu_item_new());
    append_menu_item(help_menu, "_Acerca de HI-FI Studio...", G_CALLBACK(on_menu_about), mt);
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

    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("document-new", "Nueva", G_CALLBACK(on_tool_new_pl), mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("document-open", "Abrir...", G_CALLBACK(on_tool_open), mt), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), gtk_separator_tool_item_new(), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-cut", "Cortar", G_CALLBACK(on_tool_cut), mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-copy", "Copiar", G_CALLBACK(on_tool_copy), mt), -1);
    gtk_toolbar_insert(GTK_TOOLBAR(tb), create_tool_button("edit-paste", "Pegar", G_CALLBACK(on_tool_paste), mt), -1);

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

    gtk_toolbar_insert(GTK_TOOLBAR(tb), gtk_separator_tool_item_new(), -1);

    gtk_toolbar_insert(GTK_TOOLBAR(tb),
        create_tool_button("multimedia-volume-control", "Ecualizador",
                           G_CALLBACK(on_tool_eq), mt), -1);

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
