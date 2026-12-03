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
#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

#include "remmina/types.h"
#include "remmina_file.h"
#include "remmina_log.h"
#include "remotter_error_report.h"
#include "remmina/remmina_trace_calls.h"

gchar *remotter_error_headline(const gchar *message)
{
	const gchar *blank;

	if (!message)
		return g_strdup("");
	blank = strstr(message, "\n\n");
	if (!blank)
		return g_strdup(message);
	return g_strndup(message, blank - message);
}

static const gchar *display_backend(void)
{
	GdkDisplay *d = gdk_display_get_default();

	if (!d)
		return "none";
#ifdef GDK_WINDOWING_WAYLAND
	if (GDK_IS_WAYLAND_DISPLAY(d))
		return "Wayland";
#endif
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(d))
		return "X11";
#endif
	return G_OBJECT_TYPE_NAME(d);
}

static const gchar *resolution_text(RemminaFile *file, gchar **owned)
{
	gint mode = remmina_file_get_int(file, "resolution_mode", RES_INVALID);
	gint w = remmina_file_get_int(file, "resolution_width", 0);
	gint h = remmina_file_get_int(file, "resolution_height", 0);

	*owned = NULL;
	switch (mode) {
	case RES_USE_CLIENT:
		return _("client resolution");
	case RES_USE_INITIAL_WINDOW_SIZE:
		return _("initial window size");
	case RES_USE_CUSTOM:
		*owned = g_strdup_printf("%dx%d", w, h);
		return *owned;
	default:
		if (w > 0 && h > 0) {
			*owned = g_strdup_printf("%dx%d", w, h);
			return *owned;
		}
		return _("initial window size");
	}
}

#define ROW(label, value) g_string_append_printf(out, "  %-14s %s\n", label, value)

gchar *remotter_error_report_build(RemminaFile *file, const gchar *message)
{
	TRACE_CALL(__func__);
	GString *out = g_string_new(NULL);
	GDateTime *now = g_date_time_new_now_local();
	gchar *when = g_date_time_format(now, "%Y-%m-%d %H:%M:%S %Z (%z)");
	gchar *headline = remotter_error_headline(message);
	const gchar *details = message ? strstr(message, "\n\n") : NULL;
	struct utsname un;
	gchar *os, *tmp, *client;

	g_date_time_unref(now);

	g_string_append_printf(out, "Remotter %s — %s\n", VERSION, _("connection error report"));
	g_string_append(out, "========================================\n");
	g_string_append_printf(out, "%s\n\n", headline);

	g_string_append(out, _("Connection\n"));
	ROW(_("Time:"), when);
	if (file) {
		const gchar *name = remmina_file_get_string(file, "name");
		const gchar *filename = remmina_file_get_filename(file);
		const gchar *protocol = remmina_file_get_string(file, "protocol");
		const gchar *server = remmina_file_get_string(file, "server");
		const gchar *user = remmina_file_get_string(file, "username");
		const gchar *domain = remmina_file_get_string(file, "domain");
		gchar *res_owned;

		ROW(_("Profile:"), name ? name : "?");
		ROW(_("Saved as:"), filename ? filename : _("not saved (Quick Connect)"));
		ROW(_("Protocol:"), protocol ? protocol : "?");
		ROW(_("Server:"), (server && *server) ? server : "?");
		if (user && *user) {
			tmp = (domain && *domain) ? g_strdup_printf("%s\\%s", domain, user) : g_strdup(user);
			ROW(_("User:"), tmp);
			g_free(tmp);
		} else {
			ROW(_("User:"), _("(asked when connecting)"));
		}
		if (remmina_file_get_int(file, "ssh_tunnel_enabled", FALSE)) {
			const gchar *sshs = remmina_file_get_string(file, "ssh_tunnel_server");
			const gchar *sshu = remmina_file_get_string(file, "ssh_tunnel_username");
			tmp = g_strdup_printf(_("yes, through %s as %s"), (sshs && *sshs) ? sshs : _("the server itself"),
					      (sshu && *sshu) ? sshu : "?");
			ROW(_("SSH tunnel:"), tmp);
			g_free(tmp);
		} else {
			ROW(_("SSH tunnel:"), _("no"));
		}
		ROW(_("Resolution:"), resolution_text(file, &res_owned));
		g_free(res_owned);
	}

	os = g_get_os_info(G_OS_INFO_KEY_PRETTY_NAME);
	if (uname(&un) == 0)
		client = g_strdup_printf("%s, %s %s, GTK %u.%u.%u, %s", os ? os : "?", un.sysname, un.release,
					 gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version(),
					 display_backend());
	else
		client = g_strdup_printf("%s, GTK %u.%u.%u, %s", os ? os : "?",
					 gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version(),
					 display_backend());
	ROW(_("This computer:"), client);
	g_free(client);
	g_free(os);
	if (g_getenv("FLATPAK_ID"))
		ROW(_("Package:"), "Flatpak");

	g_string_append(out, "\n");
	if (details) {
		/* The plugin's technical section, as it wrote it */
		g_string_append(out, details + 2);
	} else {
		g_string_append(out, _("No further details were given by the protocol plugin.\n"));
		g_string_append(out, _("Run “remotter” from a terminal to see its debug output.\n"));
	}

	g_free(when);
	g_free(headline);
	return g_string_free(out, FALSE);
}

gchar *remotter_error_report_log_path(void)
{
	return g_build_filename(g_get_user_data_dir(), "remotter", "connection-errors.log", NULL);
}

void remotter_error_report_save(const gchar *report)
{
	TRACE_CALL(__func__);
	gchar *path = remotter_error_report_log_path();
	gchar *dir = g_path_get_dirname(path);
	FILE *f;

	if (g_mkdir_with_parents(dir, 0700) == 0 && (f = g_fopen(path, "a")) != NULL) {
		fprintf(f, "%s\n\n", report);
		fclose(f);
	} else {
		g_warning("Remotter: could not write the error log %s", path);
	}
	/* Also in Remmina's own debug window (Help → Debugging) */
	remmina_log_print(report);
	remmina_log_print("\n");
	g_free(dir);
	g_free(path);
}

/* ---- The dialog, for errors before a connection window exists ---- */

static void copy_clicked(GtkButton *button, gpointer user_data)
{
	const gchar *report = user_data;

	gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), report, -1);
	gtk_button_set_label(button, _("Copied"));
}

void remotter_error_dialog_run(GtkWindow *parent, RemminaFile *file, const gchar *message)
{
	TRACE_CALL(__func__);
	GtkWidget *dialog, *area, *sw, *tv, *copy, *expander;
	gchar *headline = remotter_error_headline(message);
	gchar *report = remotter_error_report_build(file, message);

	remotter_error_report_save(report);

	dialog = gtk_message_dialog_new(parent, GTK_DIALOG_DESTROY_WITH_PARENT | GTK_DIALOG_MODAL,
					GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", headline);
	area = gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(dialog));

	sw = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(sw), 260);
	gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(sw), 560);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
	tv = gtk_text_view_new();
	gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
	gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), report, -1);
	gtk_container_add(GTK_CONTAINER(sw), tv);
	/* Closed at first, as in the error panel */
	expander = gtk_expander_new_with_mnemonic(_("_Technical details"));
	gtk_expander_set_expanded(GTK_EXPANDER(expander), FALSE);
	gtk_container_add(GTK_CONTAINER(expander), sw);
	gtk_box_pack_start(GTK_BOX(area), expander, TRUE, TRUE, 0);

	copy = gtk_button_new_with_label(_("Copy report"));
	g_signal_connect(copy, "clicked", G_CALLBACK(copy_clicked), report);
	/* Its response, NONE, runs the dialog again instead of closing it */
	gtk_dialog_add_action_widget(GTK_DIALOG(dialog), copy, GTK_RESPONSE_NONE);

	gtk_window_set_resizable(GTK_WINDOW(dialog), TRUE);
	gtk_widget_show_all(dialog);
	while (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_NONE)
		;
	gtk_widget_destroy(dialog);
	g_free(report);
	g_free(headline);
}
