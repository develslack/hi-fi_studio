#include "core/mpris_service.h"
#include <gio/gio.h>

#define MPRIS_BUS_NAME     "org.mpris.MediaPlayer2.hifistudio"
#define MPRIS_OBJECT_PATH  "/org/mpris/MediaPlayer2"
#define MPRIS_ROOT_IFACE   "org.mpris.MediaPlayer2"
#define MPRIS_PLAYER_IFACE "org.mpris.MediaPlayer2.Player"

static const gchar MPRIS_INTROSPECTION_XML[] =
    "<node>"
    "  <interface name='org.mpris.MediaPlayer2'>"
    "    <method name='Raise'/>"
    "    <method name='Quit'/>"
    "    <property name='CanQuit' type='b' access='read'/>"
    "    <property name='CanRaise' type='b' access='read'/>"
    "    <property name='HasTrackList' type='b' access='read'/>"
    "    <property name='Identity' type='s' access='read'/>"
    "    <property name='DesktopEntry' type='s' access='read'/>"
    "    <property name='SupportedUriSchemes' type='as' access='read'/>"
    "    <property name='SupportedMimeTypes' type='as' access='read'/>"
    "  </interface>"
    "  <interface name='org.mpris.MediaPlayer2.Player'>"
    "    <method name='Next'/>"
    "    <method name='Previous'/>"
    "    <method name='Pause'/>"
    "    <method name='PlayPause'/>"
    "    <method name='Stop'/>"
    "    <method name='Play'/>"
    "    <method name='Seek'>"
    "      <arg direction='in' name='Offset' type='x'/>"
    "    </method>"
    "    <method name='SetPosition'>"
    "      <arg direction='in' name='TrackId' type='o'/>"
    "      <arg direction='in' name='Position' type='x'/>"
    "    </method>"
    "    <method name='OpenUri'>"
    "      <arg direction='in' name='Uri' type='s'/>"
    "    </method>"
    "    <signal name='Seeked'>"
    "      <arg name='Position' type='x'/>"
    "    </signal>"
    "    <property name='PlaybackStatus' type='s' access='read'/>"
    "    <property name='Rate' type='d' access='readwrite'/>"
    "    <property name='Metadata' type='a{sv}' access='read'/>"
    "    <property name='Volume' type='d' access='readwrite'/>"
    "    <property name='Position' type='x' access='read'/>"
    "    <property name='MinimumRate' type='d' access='read'/>"
    "    <property name='MaximumRate' type='d' access='read'/>"
    "    <property name='CanGoNext' type='b' access='read'/>"
    "    <property name='CanGoPrevious' type='b' access='read'/>"
    "    <property name='CanPlay' type='b' access='read'/>"
    "    <property name='CanPause' type='b' access='read'/>"
    "    <property name='CanSeek' type='b' access='read'/>"
    "    <property name='CanControl' type='b' access='read'/>"
    "  </interface>"
    "</node>";

struct _MprisService {
    guint owner_id;
    GDBusConnection *conn;
    GDBusNodeInfo *introspection;
    guint root_reg_id;
    guint player_reg_id;
    MprisCallbacks callbacks;
    gpointer user_data;

    gchar *playback_status;
    gchar *title;
    gchar *artist;
    gchar *album;
    gchar *art_uri;
    gint64 duration_us;
    gdouble volume;
};

static GVariant *build_metadata_variant(const MprisService *ms)
{
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));

    g_variant_builder_add(&b, "{sv}", "mpris:trackid",
                          g_variant_new_object_path("/org/hifistudio/track/1"));

    if (ms->duration_us > 0) {
        g_variant_builder_add(&b, "{sv}", "mpris:length",
                              g_variant_new_int64(ms->duration_us));
    }

    if (ms->title != NULL && *ms->title != '\0') {
        g_variant_builder_add(&b, "{sv}", "xesam:title",
                              g_variant_new_string(ms->title));
    }

    if (ms->artist != NULL && *ms->artist != '\0') {
        const gchar *artists[] = { ms->artist, NULL };
        g_variant_builder_add(&b, "{sv}", "xesam:artist",
                              g_variant_new_strv(artists, -1));
    }

    if (ms->album != NULL && *ms->album != '\0') {
        g_variant_builder_add(&b, "{sv}", "xesam:album",
                              g_variant_new_string(ms->album));
    }

    if (ms->art_uri != NULL && *ms->art_uri != '\0') {
        g_variant_builder_add(&b, "{sv}", "mpris:artUrl",
                              g_variant_new_string(ms->art_uri));
    }

    return g_variant_builder_end(&b);
}

static void emit_player_property_changed(MprisService *ms, const gchar *prop_name, GVariant *val)
{
    if (ms == NULL || ms->conn == NULL) {
        if (val != NULL) g_variant_unref(val);
        return;
    }

    GVariantBuilder changed;
    g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&changed, "{sv}", prop_name, val);

    GVariantBuilder invalidated;
    g_variant_builder_init(&invalidated, G_VARIANT_TYPE("as"));

    g_dbus_connection_emit_signal(ms->conn,
                                  NULL,
                                  MPRIS_OBJECT_PATH,
                                  "org.freedesktop.DBus.Properties",
                                  "PropertiesChanged",
                                  g_variant_new("(sa{sv}as)",
                                                MPRIS_PLAYER_IFACE,
                                                &changed,
                                                &invalidated),
                                  NULL);
}

static void handle_root_method_call(GDBusConnection *conn, const gchar *sender,
                                    const gchar *object_path, const gchar *interface_name,
                                    const gchar *method_name, GVariant *parameters,
                                    GDBusMethodInvocation *invocation, gpointer user_data)
{
    (void)conn; (void)sender; (void)object_path; (void)interface_name; (void)parameters;
    MprisService *ms = (MprisService *)user_data;

    if (g_strcmp0(method_name, "Raise") == 0) {
        if (ms->callbacks.on_raise != NULL) ms->callbacks.on_raise(ms->user_data);
    } else if (g_strcmp0(method_name, "Quit") == 0) {
        if (ms->callbacks.on_quit != NULL) ms->callbacks.on_quit(ms->user_data);
    }

    g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *handle_root_get_property(GDBusConnection *conn, const gchar *sender,
                                          const gchar *object_path, const gchar *interface_name,
                                          const gchar *property_name, GError **error,
                                          gpointer user_data)
{
    (void)conn; (void)sender; (void)object_path; (void)interface_name; (void)error; (void)user_data;

    if (g_strcmp0(property_name, "CanQuit") == 0)      return g_variant_new_boolean(TRUE);
    if (g_strcmp0(property_name, "CanRaise") == 0)     return g_variant_new_boolean(TRUE);
    if (g_strcmp0(property_name, "HasTrackList") == 0) return g_variant_new_boolean(FALSE);
    if (g_strcmp0(property_name, "Identity") == 0)     return g_variant_new_string("HI-FI Studio");
    if (g_strcmp0(property_name, "DesktopEntry") == 0) return g_variant_new_string("hifiStudio");

    if (g_strcmp0(property_name, "SupportedUriSchemes") == 0) {
        const gchar *schemes[] = { "file", "cdda", NULL };
        return g_variant_new_strv(schemes, -1);
    }
    if (g_strcmp0(property_name, "SupportedMimeTypes") == 0) {
        const gchar *mimes[] = { "audio/mpeg", "audio/ogg", "audio/flac", "audio/x-wav", NULL };
        return g_variant_new_strv(mimes, -1);
    }

    return NULL;
}

static void handle_player_method_call(GDBusConnection *conn, const gchar *sender,
                                      const gchar *object_path, const gchar *interface_name,
                                      const gchar *method_name, GVariant *parameters,
                                      GDBusMethodInvocation *invocation, gpointer user_data)
{
    (void)conn; (void)sender; (void)object_path; (void)interface_name;
    MprisService *ms = (MprisService *)user_data;

    if (g_strcmp0(method_name, "Play") == 0) {
        if (ms->callbacks.on_play != NULL) ms->callbacks.on_play(ms->user_data);
    } else if (g_strcmp0(method_name, "Pause") == 0) {
        if (ms->callbacks.on_pause != NULL) ms->callbacks.on_pause(ms->user_data);
    } else if (g_strcmp0(method_name, "PlayPause") == 0) {
        if (ms->callbacks.on_play_pause != NULL) ms->callbacks.on_play_pause(ms->user_data);
    } else if (g_strcmp0(method_name, "Stop") == 0) {
        if (ms->callbacks.on_stop != NULL) ms->callbacks.on_stop(ms->user_data);
    } else if (g_strcmp0(method_name, "Next") == 0) {
        if (ms->callbacks.on_next != NULL) ms->callbacks.on_next(ms->user_data);
    } else if (g_strcmp0(method_name, "Previous") == 0) {
        if (ms->callbacks.on_previous != NULL) ms->callbacks.on_previous(ms->user_data);
    } else if (g_strcmp0(method_name, "Seek") == 0) {
        gint64 offset_us = 0;
        g_variant_get(parameters, "(x)", &offset_us);
        if (ms->callbacks.on_seek_offset != NULL) {
            ms->callbacks.on_seek_offset((gdouble)offset_us / 1000000.0, ms->user_data);
        }
    } else if (g_strcmp0(method_name, "SetPosition") == 0) {
        const gchar *track_id = NULL;
        gint64 pos_us = 0;
        g_variant_get(parameters, "(&ox)", &track_id, &pos_us);
        if (ms->callbacks.on_set_position != NULL) {
            ms->callbacks.on_set_position((gdouble)pos_us / 1000000.0, ms->user_data);
        }
    }

    g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *handle_player_get_property(GDBusConnection *conn, const gchar *sender,
                                            const gchar *object_path, const gchar *interface_name,
                                            const gchar *property_name, GError **error,
                                            gpointer user_data)
{
    (void)conn; (void)sender; (void)object_path; (void)interface_name; (void)error;
    MprisService *ms = (MprisService *)user_data;

    if (g_strcmp0(property_name, "PlaybackStatus") == 0) {
        return g_variant_new_string(ms->playback_status ? ms->playback_status : "Stopped");
    }
    if (g_strcmp0(property_name, "Rate") == 0 ||
        g_strcmp0(property_name, "MinimumRate") == 0 ||
        g_strcmp0(property_name, "MaximumRate") == 0) {
        return g_variant_new_double(1.0);
    }
    if (g_strcmp0(property_name, "Metadata") == 0) {
        return build_metadata_variant(ms);
    }
    if (g_strcmp0(property_name, "Volume") == 0) {
        return g_variant_new_double(ms->volume);
    }
    if (g_strcmp0(property_name, "Position") == 0) {
        gdouble pos_sec = ms->callbacks.get_position ? ms->callbacks.get_position(ms->user_data) : 0.0;
        return g_variant_new_int64((gint64)(pos_sec * 1000000.0));
    }
    if (g_strcmp0(property_name, "CanGoNext") == 0 ||
        g_strcmp0(property_name, "CanGoPrevious") == 0 ||
        g_strcmp0(property_name, "CanPlay") == 0 ||
        g_strcmp0(property_name, "CanPause") == 0 ||
        g_strcmp0(property_name, "CanSeek") == 0 ||
        g_strcmp0(property_name, "CanControl") == 0) {
        return g_variant_new_boolean(TRUE);
    }

    return NULL;
}

static gboolean handle_player_set_property(GDBusConnection *conn, const gchar *sender,
                                           const gchar *object_path, const gchar *interface_name,
                                           const gchar *property_name, GVariant *value,
                                           GError **error, gpointer user_data)
{
    (void)conn; (void)sender; (void)object_path; (void)interface_name; (void)error;
    MprisService *ms = (MprisService *)user_data;

    if (g_strcmp0(property_name, "Volume") == 0) {
        gdouble vol = CLAMP(g_variant_get_double(value), 0.0, 1.0);
        ms->volume = vol;
        if (ms->callbacks.on_set_volume != NULL) {
            ms->callbacks.on_set_volume(vol, ms->user_data);
        }
        return TRUE;
    }

    return TRUE;
}

static const GDBusInterfaceVTable ROOT_VTABLE = {
    handle_root_method_call,
    handle_root_get_property,
    NULL,
    { 0 }
};

static const GDBusInterfaceVTable PLAYER_VTABLE = {
    handle_player_method_call,
    handle_player_get_property,
    handle_player_set_property,
    { 0 }
};

static void on_bus_acquired(GDBusConnection *conn, const gchar *name, gpointer user_data)
{
    (void)name;
    MprisService *ms = (MprisService *)user_data;
    ms->conn = conn;

    GDBusInterfaceInfo *root_info = g_dbus_node_info_lookup_interface(
        ms->introspection, MPRIS_ROOT_IFACE);
    GDBusInterfaceInfo *player_info = g_dbus_node_info_lookup_interface(
        ms->introspection, MPRIS_PLAYER_IFACE);

    if (root_info != NULL) {
        ms->root_reg_id = g_dbus_connection_register_object(
            conn, MPRIS_OBJECT_PATH, root_info, &ROOT_VTABLE, ms, NULL, NULL);
    }
    if (player_info != NULL) {
        ms->player_reg_id = g_dbus_connection_register_object(
            conn, MPRIS_OBJECT_PATH, player_info, &PLAYER_VTABLE, ms, NULL, NULL);
    }
}

MprisService *mpris_service_create(const MprisCallbacks *callbacks, gpointer user_data)
{
    MprisService *ms = g_new0(MprisService, 1);
    if (callbacks != NULL) {
        ms->callbacks = *callbacks;
    }
    ms->user_data = user_data;
    ms->playback_status = g_strdup("Stopped");
    ms->volume = 0.8;

    ms->introspection = g_dbus_node_info_new_for_xml(MPRIS_INTROSPECTION_XML, NULL);
    if (ms->introspection != NULL) {
        ms->owner_id = g_bus_own_name(G_BUS_TYPE_SESSION,
                                      MPRIS_BUS_NAME,
                                      G_BUS_NAME_OWNER_FLAGS_NONE,
                                      on_bus_acquired,
                                      NULL,
                                      NULL,
                                      ms,
                                      NULL);
    }

    return ms;
}

void mpris_service_update_playback_status(MprisService *ms, const gchar *status)
{
    if (ms == NULL || status == NULL) return;
    if (g_strcmp0(ms->playback_status, status) == 0) return;

    g_free(ms->playback_status);
    ms->playback_status = g_strdup(status);
    emit_player_property_changed(ms, "PlaybackStatus", g_variant_new_string(ms->playback_status));
}

void mpris_service_update_metadata(MprisService *ms, const gchar *title,
                                   const gchar *artist, const gchar *album,
                                   gint duration_sec, const gchar *cover_path)
{
    if (ms == NULL) return;

    g_free(ms->title);   ms->title   = g_strdup(title ? title : "");
    g_free(ms->artist);  ms->artist  = g_strdup(artist ? artist : "");
    g_free(ms->album);   ms->album   = g_strdup(album ? album : "");
    ms->duration_us = (duration_sec > 0) ? ((gint64)duration_sec * 1000000) : 0;

    g_clear_pointer(&ms->art_uri, g_free);
    if (cover_path != NULL && g_file_test(cover_path, G_FILE_TEST_IS_REGULAR)) {
        ms->art_uri = g_filename_to_uri(cover_path, NULL, NULL);
    }

    emit_player_property_changed(ms, "Metadata", build_metadata_variant(ms));
}

void mpris_service_update_volume(MprisService *ms, gdouble volume)
{
    if (ms == NULL) return;
    ms->volume = CLAMP(volume, 0.0, 1.0);
    emit_player_property_changed(ms, "Volume", g_variant_new_double(ms->volume));
}

void mpris_service_free(MprisService *ms)
{
    if (ms == NULL) return;

    if (ms->conn != NULL) {
        if (ms->root_reg_id > 0) {
            g_dbus_connection_unregister_object(ms->conn, ms->root_reg_id);
        }
        if (ms->player_reg_id > 0) {
            g_dbus_connection_unregister_object(ms->conn, ms->player_reg_id);
        }
    }
    if (ms->owner_id > 0) {
        g_bus_unown_name(ms->owner_id);
    }
    if (ms->introspection != NULL) {
        g_dbus_node_info_unref(ms->introspection);
    }

    g_free(ms->playback_status);
    g_free(ms->title);
    g_free(ms->artist);
    g_free(ms->album);
    g_free(ms->art_uri);
    g_free(ms);
}
