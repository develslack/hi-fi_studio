#include "ui/equalizer_dialog.h"

typedef enum {
    EQ_PRESET_FLAT = 0,
    EQ_PRESET_POP,
    EQ_PRESET_ROCK,
    EQ_PRESET_SOFT,
    EQ_PRESET_SOFT_ROCK,
    EQ_PRESET_REGGAE,
    EQ_PRESET_CLASSIC,
    EQ_PRESET_CUSTOM,
    EQ_PRESET_COUNT
} EqPresetId;

typedef struct {
    const gchar *name;
    gdouble bands[AUDIO_EQ_BANDS];
} EqPresetDef;

static const EqPresetDef EQ_PRESETS[] = {
    { "Flat (Plano)", {  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0 } },
    { "Pop",          { -1.5,  3.0,  4.5,  5.0,  3.5,  0.0, -1.5, -1.5, -1.0, -1.0 } },
    { "Rock",         {  5.0,  3.5, -3.0, -5.0, -2.0,  2.5,  5.5,  6.5,  6.5,  6.5 } },
    { "Soft",         {  3.0,  1.0,  0.0, -1.5,  0.0,  2.5,  5.0,  6.0,  6.5,  7.0 } },
    { "Soft Rock",    {  2.5,  2.5,  1.5,  0.0, -2.5, -3.5, -2.0,  0.0,  1.5,  5.0 } },
    { "Reggae",       {  0.0,  0.0,  0.0, -3.5,  0.0,  4.0,  4.0,  0.0,  0.0,  0.0 } },
    { "Classic",      {  0.0,  0.0,  0.0,  0.0,  0.0,  0.0, -4.5, -4.5, -4.5, -6.0 } },
    { "Personalizado",{  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0,  0.0 } }
};

static const gchar *BAND_LABELS[AUDIO_EQ_BANDS] = {
    "29 Hz", "59 Hz", "119 Hz", "237 Hz", "474 Hz",
    "947 Hz", "1.9 kHz", "3.8 kHz", "7.5 kHz", "15 kHz"
};

struct _EqualizerDialog {
    GtkWidget *window;
    GtkWidget *enable_switch;
    GtkWidget *preset_combo;
    GtkWidget *sliders_box;
    GtkWidget *scales[AUDIO_EQ_BANDS];
    GtkWidget *val_labels[AUDIO_EQ_BANDS];
    AudioEngine *engine;
    gboolean enabled;
    gint active_preset;
    gdouble custom_bands[AUDIO_EQ_BANDS];
    gboolean suppress_signals;
};

static gchar *get_config_file_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "hifiStudio", "equalizer.conf", NULL);
}

static void save_config(const EqualizerDialog *eq)
{
    gchar *path = get_config_file_path();
    gchar *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);

    GKeyFile *kf = g_key_file_new();
    g_key_file_set_boolean(kf, "Equalizer", "Enabled", eq->enabled);
    g_key_file_set_integer(kf, "Equalizer", "Preset", eq->active_preset);
    g_key_file_set_double_list(kf, "Equalizer", "CustomBands",
                               (gdouble *)eq->custom_bands, AUDIO_EQ_BANDS);

    g_key_file_save_to_file(kf, path, NULL);
    g_key_file_free(kf);
    g_free(path);
}

static void load_config(EqualizerDialog *eq)
{
    eq->enabled = TRUE;
    eq->active_preset = EQ_PRESET_FLAT;
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        eq->custom_bands[i] = 0.0;
    }

    gchar *path = get_config_file_path();
    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        if (g_key_file_has_key(kf, "Equalizer", "Enabled", NULL)) {
            eq->enabled = g_key_file_get_boolean(kf, "Equalizer", "Enabled", NULL);
        }
        if (g_key_file_has_key(kf, "Equalizer", "Preset", NULL)) {
            gint p = g_key_file_get_integer(kf, "Equalizer", "Preset", NULL);
            if (p >= 0 && p < EQ_PRESET_COUNT) {
                eq->active_preset = p;
            }
        }
        gsize len = 0;
        gdouble *vals = g_key_file_get_double_list(kf, "Equalizer", "CustomBands", &len, NULL);
        if (vals != NULL) {
            gsize count = MIN(len, (gsize)AUDIO_EQ_BANDS);
            for (gsize i = 0; i < count; i++) {
                eq->custom_bands[i] = CLAMP(vals[i], -12.0, 12.0);
            }
            g_free(vals);
        }
    }

    g_key_file_free(kf);
    g_free(path);
}

static void update_value_label(EqualizerDialog *eq, gint band, gdouble val)
{
    gchar buf[16];
    if (val > 0.05) {
        g_snprintf(buf, sizeof(buf), "+%.1f", val);
    } else if (val < -0.05) {
        g_snprintf(buf, sizeof(buf), "%.1f", val);
    } else {
        g_strlcpy(buf, "0.0", sizeof(buf));
    }
    gtk_label_set_text(GTK_LABEL(eq->val_labels[band]), buf);
}

static void apply_preset_to_ui_and_engine(EqualizerDialog *eq, gint preset_idx)
{
    const gdouble *gains = (preset_idx == EQ_PRESET_CUSTOM)
                               ? eq->custom_bands
                               : EQ_PRESETS[preset_idx].bands;

    eq->suppress_signals = TRUE;
    gtk_combo_box_set_active(GTK_COMBO_BOX(eq->preset_combo), preset_idx);
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        gtk_range_set_value(GTK_RANGE(eq->scales[i]), gains[i]);
        update_value_label(eq, i, gains[i]);
    }
    eq->suppress_signals = FALSE;

    audio_engine_set_eq_enabled(eq->engine, eq->enabled);
    audio_engine_set_eq_bands(eq->engine, gains);
}

static void on_enable_switch_toggled(GObject *obj, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    EqualizerDialog *eq = (EqualizerDialog *)data;
    if (eq->suppress_signals) return;

    eq->enabled = gtk_switch_get_active(GTK_SWITCH(obj));
    gtk_widget_set_sensitive(eq->sliders_box, eq->enabled);
    gtk_widget_set_sensitive(eq->preset_combo, eq->enabled);
    audio_engine_set_eq_enabled(eq->engine, eq->enabled);
    save_config(eq);
}

static void on_preset_changed(GtkComboBox *combo, gpointer data)
{
    EqualizerDialog *eq = (EqualizerDialog *)data;
    if (eq->suppress_signals) return;

    gint idx = gtk_combo_box_get_active(combo);
    if (idx < 0 || idx >= EQ_PRESET_COUNT) return;

    eq->active_preset = idx;
    apply_preset_to_ui_and_engine(eq, idx);
    save_config(eq);
}

static void on_band_value_changed(GtkRange *range, gpointer data)
{
    EqualizerDialog *eq = (EqualizerDialog *)data;
    if (eq->suppress_signals) return;

    gint band = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(range), "eq-band-index"));
    gdouble val = gtk_range_get_value(range);
    update_value_label(eq, band, val);

    /* Al mover manualmente un deslizador, sincronizamos la curva personalizada */
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        eq->custom_bands[i] = gtk_range_get_value(GTK_RANGE(eq->scales[i]));
    }

    if (eq->active_preset != EQ_PRESET_CUSTOM) {
        eq->active_preset = EQ_PRESET_CUSTOM;
        eq->suppress_signals = TRUE;
        gtk_combo_box_set_active(GTK_COMBO_BOX(eq->preset_combo), EQ_PRESET_CUSTOM);
        eq->suppress_signals = FALSE;
    }

    audio_engine_set_eq_band(eq->engine, band, val);
    save_config(eq);
}

static void on_reset_flat_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    EqualizerDialog *eq = (EqualizerDialog *)data;
    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        eq->custom_bands[i] = 0.0;
    }
    eq->active_preset = EQ_PRESET_FLAT;
    apply_preset_to_ui_and_engine(eq, EQ_PRESET_FLAT);
    save_config(eq);
}

static void on_close_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    EqualizerDialog *eq = (EqualizerDialog *)data;
    gtk_widget_hide(eq->window);
}

EqualizerDialog *equalizer_dialog_create(GtkWindow *parent, AudioEngine *engine)
{
    EqualizerDialog *eq = g_new0(EqualizerDialog, 1);
    eq->engine = engine;
    load_config(eq);

    eq->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(eq->window), "Ecualizador Gráfico (10 Bandas) — HI-FI Studio");
    gtk_window_set_transient_for(GTK_WINDOW(eq->window), parent);
    gtk_window_set_type_hint(GTK_WINDOW(eq->window), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_default_size(GTK_WINDOW(eq->window), 660, 340);
    gtk_window_set_resizable(GTK_WINDOW(eq->window), FALSE);
    g_signal_connect(eq->window, "delete-event", G_CALLBACK(gtk_widget_hide_on_delete), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 14);
    gtk_container_add(GTK_CONTAINER(eq->window), vbox);

    /* Barra superior: Activar + Selector de preajustes + Reiniciar */
    GtkWidget *top_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);

    GtkWidget *en_lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(en_lbl), "<b>Ecualizador:</b>");
    eq->enable_switch = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(eq->enable_switch), eq->enabled);
    g_signal_connect(eq->enable_switch, "notify::active",
                     G_CALLBACK(on_enable_switch_toggled), eq);

    GtkWidget *preset_lbl = gtk_label_new("Preajuste:");
    gtk_widget_set_margin_start(preset_lbl, 12);

    eq->preset_combo = gtk_combo_box_text_new();
    for (gint i = 0; i < EQ_PRESET_COUNT; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(eq->preset_combo), EQ_PRESETS[i].name);
    }
    gtk_widget_set_hexpand(eq->preset_combo, TRUE);
    g_signal_connect(eq->preset_combo, "changed", G_CALLBACK(on_preset_changed), eq);

    GtkWidget *reset_btn = gtk_button_new_with_label("Reiniciar (Flat)");
    g_signal_connect(reset_btn, "clicked", G_CALLBACK(on_reset_flat_clicked), eq);

    gtk_box_pack_start(GTK_BOX(top_hbox), en_lbl,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top_hbox), eq->enable_switch,FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top_hbox), preset_lbl,       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top_hbox), eq->preset_combo, TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(top_hbox), reset_btn,        FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vbox), top_hbox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);

    /* Fila de 10 deslizadores verticales */
    eq->sliders_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_set_homogeneous(GTK_BOX(eq->sliders_box), TRUE);

    for (gint i = 0; i < AUDIO_EQ_BANDS; i++) {
        GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

        eq->val_labels[i] = gtk_label_new("0.0");
        gtk_widget_set_size_request(eq->val_labels[i], 46, -1);

        GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_VERTICAL, -12.0, 12.0, 0.5);
        gtk_range_set_inverted(GTK_RANGE(scale), TRUE); /* +12 dB arriba, -12 dB abajo */
        gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
        gtk_widget_set_size_request(scale, -1, 165);
        gtk_scale_add_mark(GTK_SCALE(scale),  12.0, GTK_POS_RIGHT, (i == AUDIO_EQ_BANDS - 1) ? "+12" : NULL);
        gtk_scale_add_mark(GTK_SCALE(scale),   0.0, GTK_POS_RIGHT, (i == AUDIO_EQ_BANDS - 1) ? "0 dB" : NULL);
        gtk_scale_add_mark(GTK_SCALE(scale), -12.0, GTK_POS_RIGHT, (i == AUDIO_EQ_BANDS - 1) ? "-12" : NULL);

        g_object_set_data(G_OBJECT(scale), "eq-band-index", GINT_TO_POINTER(i));
        g_signal_connect(scale, "value-changed", G_CALLBACK(on_band_value_changed), eq);
        eq->scales[i] = scale;

        GtkWidget *freq_lbl = gtk_label_new(NULL);
        gchar *markup = g_markup_printf_escaped("<small>%s</small>", BAND_LABELS[i]);
        gtk_label_set_markup(GTK_LABEL(freq_lbl), markup);
        g_free(markup);

        gtk_box_pack_start(GTK_BOX(col), eq->val_labels[i], FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(col), scale,             TRUE,  TRUE,  0);
        gtk_box_pack_start(GTK_BOX(col), freq_lbl,          FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(eq->sliders_box), col, TRUE, TRUE, 0);
    }

    gtk_box_pack_start(GTK_BOX(vbox), eq->sliders_box, TRUE, TRUE, 2);

    /* Pie con botón Cerrar */
    GtkWidget *bottom_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *hint_lbl = gtk_label_new("Los ajustes se aplican en tiempo real y se guardan automáticamente.");
    gtk_widget_set_halign(hint_lbl, GTK_ALIGN_START);
    GtkWidget *close_btn = gtk_button_new_with_mnemonic("_Cerrar");
    g_signal_connect(close_btn, "clicked", G_CALLBACK(on_close_clicked), eq);

    gtk_box_pack_start(GTK_BOX(bottom_hbox), hint_lbl,  TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(bottom_hbox), close_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), bottom_hbox, FALSE, FALSE, 0);

    /* Sincronizar estado inicial cargado desde equalizer.conf */
    gtk_widget_set_sensitive(eq->sliders_box, eq->enabled);
    gtk_widget_set_sensitive(eq->preset_combo, eq->enabled);
    apply_preset_to_ui_and_engine(eq, eq->active_preset);

    return eq;
}

void equalizer_dialog_show(EqualizerDialog *eq)
{
    if (eq != NULL && eq->window != NULL) {
        gtk_widget_show_all(eq->window);
        gtk_window_present(GTK_WINDOW(eq->window));
    }
}

void equalizer_dialog_free(EqualizerDialog *eq)
{
    if (eq != NULL) {
        if (eq->window != NULL) {
            gtk_widget_destroy(eq->window);
        }
        g_free(eq);
    }
}
