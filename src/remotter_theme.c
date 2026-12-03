/*
 * Remotter - a Remmina fork for checking customers' servers
 * Copyright (C) 2026 Digitalku
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 *  In addition, as a special exception, the copyright holders give
 *  permission to link the code of portions of this program with the
 *  OpenSSL library under certain conditions as described in each
 *  individual source file, and distribute linked combinations
 *  including the two.
 */

#include "config.h"
#include <gio/gio.h>
#include <gtk/gtk.h>
#include "remmina_pref.h"
#include "remotter_theme.h"
#include "remmina/remmina_trace_calls.h"

#define PORTAL_BUS_NAME "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define PORTAL_SETTINGS "org.freedesktop.portal.Settings"
#define APPEARANCE "org.freedesktop.appearance"

/* org.freedesktop.appearance color-scheme: 0 no preference, 1 dark, 2 light */
static guint32 color_scheme = 0;
static GDBusProxy *settings_proxy = NULL;

gboolean remotter_theme_prefer_dark(void)
{
	return remmina_pref.dark_theme || color_scheme == 1;
}

/* Is a GTK 3 theme of that name installed here, or built into GTK? */
static gboolean theme_available(const gchar *name)
{
	const gchar *const *dirs;
	gchar *path;
	gboolean found = FALSE;
	gint i;

	if (!name || !*name)
		return FALSE;
	if (g_strcmp0(name, "Adwaita") == 0 || g_strcmp0(name, "HighContrast") == 0 ||
	    g_strcmp0(name, "HighContrastInverse") == 0)
		return TRUE;

	path = g_build_filename(g_get_user_data_dir(), "themes", name, "gtk-3.0", "gtk.css", NULL);
	found = g_file_test(path, G_FILE_TEST_EXISTS);
	g_free(path);
	if (!found) {
		path = g_build_filename(g_get_home_dir(), ".themes", name, "gtk-3.0", "gtk.css", NULL);
		found = g_file_test(path, G_FILE_TEST_EXISTS);
		g_free(path);
	}
	dirs = g_get_system_data_dirs();
	for (i = 0; !found && dirs[i]; i++) {
		path = g_build_filename(dirs[i], "themes", name, "gtk-3.0", "gtk.css", NULL);
		found = g_file_test(path, G_FILE_TEST_EXISTS);
		g_free(path);
	}
	return found;
}

/* GTK 3 drops the dark variant when the theme it is given is missing (the
 * desktop's Yaru-dark inside the Flatpak) and falls back to light Adwaita.
 * Name Adwaita ourselves then, so its dark variant applies. */
static void ensure_theme(GtkSettings *settings)
{
	gchar *name = NULL;

	g_object_get(settings, "gtk-theme-name", &name, NULL);
	if (!theme_available(name)) {
		g_debug("Remotter: GTK theme “%s” is not available here, using Adwaita", name ? name : "");
		g_object_set(settings, "gtk-theme-name", "Adwaita", NULL);
	}
	g_free(name);
}

static void on_theme_name_changed(GtkSettings *settings, GParamSpec *pspec, gpointer data)
{
	ensure_theme(settings);
}

void remotter_theme_apply(void)
{
	TRACE_CALL(__func__);
	GtkSettings *settings = gtk_settings_get_default();
	static gboolean watching = FALSE;

	if (!settings)
		return;
	ensure_theme(settings);
	if (!watching) {
		/* The desktop may name another missing theme later */
		g_signal_connect(settings, "notify::gtk-theme-name", G_CALLBACK(on_theme_name_changed), NULL);
		watching = TRUE;
	}
	g_object_set(settings, "gtk-application-prefer-dark-theme", remotter_theme_prefer_dark(), NULL);
}

/* The value may come wrapped in one or two variants */
static guint32 unwrap_uint32(GVariant *v)
{
	guint32 out = 0;

	while (v && g_variant_is_of_type(v, G_VARIANT_TYPE_VARIANT)) {
		GVariant *inner = g_variant_get_variant(v);
		g_variant_unref(v);
		v = inner;
	}
	if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
		out = g_variant_get_uint32(v);
	if (v)
		g_variant_unref(v);
	return out;
}

static void on_setting_changed(GDBusProxy *proxy, gchar *sender, gchar *signal, GVariant *params, gpointer data)
{
	const gchar *ns = NULL, *key = NULL;
	GVariant *value = NULL;

	if (g_strcmp0(signal, "SettingChanged") != 0)
		return;
	g_variant_get(params, "(&s&sv)", &ns, &key, &value);
	if (g_strcmp0(ns, APPEARANCE) == 0 && g_strcmp0(key, "color-scheme") == 0) {
		color_scheme = unwrap_uint32(value);
		value = NULL;
		remotter_theme_apply();
	}
	if (value)
		g_variant_unref(value);
}

void remotter_theme_init(void)
{
	TRACE_CALL(__func__);
	GError *err = NULL;
	GVariant *ret;

	settings_proxy = g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES,
						       NULL, PORTAL_BUS_NAME, PORTAL_PATH, PORTAL_SETTINGS, NULL, &err);
	if (!settings_proxy) {
		g_debug("Remotter: no settings portal (%s), the colour scheme stays as GTK has it",
			err ? err->message : "?");
		g_clear_error(&err);
		remotter_theme_apply();
		return;
	}

	/* ReadOne is newer; Read (deprecated) wraps the value once more */
	ret = g_dbus_proxy_call_sync(settings_proxy, "ReadOne", g_variant_new("(ss)", APPEARANCE, "color-scheme"),
				     G_DBUS_CALL_FLAGS_NONE, 2000, NULL, &err);
	if (!ret) {
		g_clear_error(&err);
		ret = g_dbus_proxy_call_sync(settings_proxy, "Read", g_variant_new("(ss)", APPEARANCE, "color-scheme"),
					     G_DBUS_CALL_FLAGS_NONE, 2000, NULL, &err);
	}
	if (ret) {
		color_scheme = unwrap_uint32(g_variant_get_child_value(ret, 0));
		g_variant_unref(ret);
	} else {
		g_debug("Remotter: cannot read the colour scheme: %s", err ? err->message : "?");
		g_clear_error(&err);
	}

	g_signal_connect(settings_proxy, "g-signal", G_CALLBACK(on_setting_changed), NULL);
	remotter_theme_apply();
}
