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
#include <string.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include "remmina_file.h"
#include "remmina_plugin_manager.h"
#include "remmina_pref.h"
#include "remotter_default_user.h"
#include "remmina/remmina_trace_calls.h"

#define KEY_ENABLED "remotter_use_for_quickconnect"

/* Remotter: RDP and VNC (SSH was removed) */
static const gchar *protocols[] = { "RDP", "VNC", NULL };

typedef struct {
	const gchar *	protocol;
	GtkWidget *	enabled;
	GtkWidget *	username;
	GtkWidget *	password;
	GtkWidget *	domain;         /* RDP only */
	GtkWidget *	grid;
} DefaultUserPage;

static gchar *default_path(const gchar *protocol)
{
	gchar *lower = g_ascii_strdown(protocol, -1);
	gchar *name = g_strdup_printf("default-user-%s.remmina", lower);
	gchar *path = g_build_filename(g_get_user_config_dir(), REMOTTER_DIR_NAME, name, NULL);

	g_free(name);
	g_free(lower);
	return path;
}

static RemminaFile *default_load(const gchar *protocol)
{
	gchar *path = default_path(protocol);
	RemminaFile *file = NULL;

	if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
		file = remmina_file_load(path);
	g_free(path);
	return file;
}

static gboolean is_set(const gchar *s)
{
	return s && *s && g_strcmp0(s, ".") != 0;
}

/* With Preferences → Login → "Enter the RDP login in Remotter" off, RDP
 * sends no default user: Windows asks for the login on its own screen. */
static gboolean skipped(const gchar *protocol)
{
	return !remmina_pref.remotter_rdp_login_in_app && g_strcmp0(protocol, "RDP") == 0;
}

gboolean remotter_default_user_apply(RemminaFile *file, const gchar *protocol)
{
	TRACE_CALL(__func__);
	RemminaFile *d;
	const gchar *s;
	gboolean filled = FALSE;

	if (!file || !protocol || skipped(protocol))
		return FALSE;
	d = default_load(protocol);
	if (!d)
		return FALSE;

	if (remmina_file_get_int(d, KEY_ENABLED, FALSE)) {
		s = remmina_file_get_string(d, "username");
		if (is_set(s)) {
			remmina_file_set_string(file, "username", s);
			filled = TRUE;
		}
		s = remmina_file_get_string(d, "password");
		if (is_set(s)) {
			remmina_file_set_string(file, "password", s);
			filled = TRUE;
		}
		s = remmina_file_get_string(d, "domain");
		if (g_strcmp0(protocol, "RDP") == 0 && is_set(s))
			remmina_file_set_string(file, "domain", s);
	}
	remmina_file_free(d);
	return filled;
}

void remotter_default_user_get_names(const gchar *protocol, gchar **username, gchar **domain)
{
	TRACE_CALL(__func__);
	RemminaFile *d;
	const gchar *s;

	if (username)
		*username = NULL;
	if (domain)
		*domain = NULL;
	if (skipped(protocol))
		return;
	d = default_load(protocol);
	if (!d)
		return;
	if (remmina_file_get_int(d, KEY_ENABLED, FALSE)) {
		s = remmina_file_get_string(d, "username");
		if (username && is_set(s))
			*username = g_strdup(s);
		s = remmina_file_get_string(d, "domain");
		if (domain && is_set(s) && g_strcmp0(protocol, "RDP") == 0)
			*domain = g_strdup(s);
	}
	remmina_file_free(d);
}

/* ---- Preferences → Login ---- */

typedef struct {
	GtkWidget *		login_in_app;
	GtkWidget *		ignore_certificate;
	GtkWidget *		rdp_note;
	DefaultUserPage		pages[G_N_ELEMENTS(protocols)];
	gboolean		saved;
} LoginPrefs;

static void password_icon_press(GtkEntry *entry, GtkEntryIconPosition pos, GdkEvent *event, gpointer data)
{
	gboolean visible = !gtk_entry_get_visibility(entry);

	gtk_entry_set_visibility(entry, visible);
	gtk_entry_set_icon_from_icon_name(entry, GTK_ENTRY_ICON_SECONDARY,
					  visible ? "com.digitalku.remotter-password-conceal-symbolic"
						  : "com.digitalku.remotter-password-reveal-symbolic");
}

static GtkWidget *grid_label(const gchar *text)
{
	GtkWidget *l = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(l), 0.0);
	return l;
}

static GtkWidget *wrapped_label(const gchar *text, gboolean dim)
{
	GtkWidget *l = gtk_label_new(text);

	gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 70);
	gtk_label_set_xalign(GTK_LABEL(l), 0.0);
	if (dim)
		gtk_style_context_add_class(gtk_widget_get_style_context(l), "dim-label");
	return l;
}

static GtkWidget *heading_label(const gchar *text)
{
	GtkWidget *l = gtk_label_new(NULL);
	gchar *markup = g_markup_printf_escaped("<b>%s</b>", text);

	gtk_label_set_markup(GTK_LABEL(l), markup);
	gtk_label_set_xalign(GTK_LABEL(l), 0.0);
	g_free(markup);
	return l;
}

static GtkWidget *page_new(DefaultUserPage *p)
{
	GtkWidget *grid = gtk_grid_new();
	RemminaFile *d = default_load(p->protocol);
	gint row = 0;

	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_container_set_border_width(GTK_CONTAINER(grid), 6);

	gtk_grid_attach(GTK_GRID(grid), grid_label(_("Use for Quick Connect")), 0, row, 1, 1);
	p->enabled = gtk_switch_new();
	gtk_widget_set_halign(p->enabled, GTK_ALIGN_START);
	gtk_grid_attach(GTK_GRID(grid), p->enabled, 1, row++, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), grid_label(_("Username")), 0, row, 1, 1);
	p->username = gtk_entry_new();
	gtk_widget_set_hexpand(p->username, TRUE);
	gtk_grid_attach(GTK_GRID(grid), p->username, 1, row++, 1, 1);

	gtk_grid_attach(GTK_GRID(grid), grid_label(_("Password")), 0, row, 1, 1);
	p->password = gtk_entry_new();
	gtk_entry_set_visibility(GTK_ENTRY(p->password), FALSE);
	gtk_entry_set_input_purpose(GTK_ENTRY(p->password), GTK_INPUT_PURPOSE_PASSWORD);
	gtk_entry_set_icon_from_icon_name(GTK_ENTRY(p->password), GTK_ENTRY_ICON_SECONDARY,
					  "com.digitalku.remotter-password-reveal-symbolic");
	gtk_entry_set_icon_tooltip_text(GTK_ENTRY(p->password), GTK_ENTRY_ICON_SECONDARY, _("Show or hide the password"));
	g_signal_connect(p->password, "icon-press", G_CALLBACK(password_icon_press), NULL);
	gtk_grid_attach(GTK_GRID(grid), p->password, 1, row++, 1, 1);

	if (g_strcmp0(p->protocol, "RDP") == 0) {
		gtk_grid_attach(GTK_GRID(grid), grid_label(_("Domain")), 0, row, 1, 1);
		p->domain = gtk_entry_new();
		gtk_entry_set_placeholder_text(GTK_ENTRY(p->domain), _("Empty for a local account"));
		gtk_grid_attach(GTK_GRID(grid), p->domain, 1, row++, 1, 1);
	}

	if (d) {
		const gchar *s;
		gtk_switch_set_active(GTK_SWITCH(p->enabled), remmina_file_get_int(d, KEY_ENABLED, FALSE));
		if (is_set(s = remmina_file_get_string(d, "username")))
			gtk_entry_set_text(GTK_ENTRY(p->username), s);
		if (is_set(s = remmina_file_get_string(d, "password")))
			gtk_entry_set_text(GTK_ENTRY(p->password), s);
		if (p->domain && is_set(s = remmina_file_get_string(d, "domain")))
			gtk_entry_set_text(GTK_ENTRY(p->domain), s);
		remmina_file_free(d);
	}
	p->grid = grid;
	return grid;
}

static void page_save(DefaultUserPage *p)
{
	gchar *path = default_path(p->protocol);
	gchar *dir = g_path_get_dirname(path);
	gchar *name = g_strdup_printf(_("Default user (%s)"), p->protocol);
	RemminaFile *file;
	gboolean enabled = gtk_switch_get_active(GTK_SWITCH(p->enabled));
	const gchar *user = gtk_entry_get_text(GTK_ENTRY(p->username));
	const gchar *pass = gtk_entry_get_text(GTK_ENTRY(p->password));

	/* Nothing to keep: remove what was there, keyring entry included */
	if (!enabled && !*user && !*pass && (!p->domain || !*gtk_entry_get_text(GTK_ENTRY(p->domain)))) {
		if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
			file = remmina_file_load(path);
			if (file) {
				remmina_file_set_string(file, "password", "");
				remmina_file_save(file);   /* clears the keyring entry */
				remmina_file_free(file);
			}
			g_unlink(path);
		}
		goto out;
	}

	g_mkdir_with_parents(dir, 0700);
	file = default_load(p->protocol);
	if (!file) {
		file = remmina_file_new();
		remmina_file_set_filename(file, path);
	}
	remmina_file_set_statefile(file);
	remmina_file_set_string(file, "name", name);
	remmina_file_set_string(file, "protocol", p->protocol);
	remmina_file_set_int(file, "disablepasswordstoring", FALSE);
	remmina_file_set_int(file, KEY_ENABLED, enabled);
	remmina_file_set_string(file, "username", user);
	remmina_file_set_string(file, "password", pass);
	if (p->domain)
		remmina_file_set_string(file, "domain", gtk_entry_get_text(GTK_ENTRY(p->domain)));
	remmina_file_save(file);
	g_chmod(path, 0600);
	remmina_file_free(file);

out:
	g_free(name);
	g_free(dir);
	g_free(path);
}

/* The RDP default user is only used while the RDP login is entered in
 * Remotter */
static void login_in_app_sync(LoginPrefs *lp)
{
	gboolean on = gtk_switch_get_active(GTK_SWITCH(lp->login_in_app));
	gint i;

	for (i = 0; protocols[i]; i++)
		if (lp->pages[i].grid && g_strcmp0(lp->pages[i].protocol, "RDP") == 0)
			gtk_widget_set_sensitive(lp->pages[i].grid, on);
	if (lp->rdp_note)
		gtk_widget_set_visible(lp->rdp_note, !on);
}

static void login_in_app_on_notify(GObject *sw, GParamSpec *pspec, gpointer data)
{
	login_in_app_sync((LoginPrefs *)data);
}

GtkWidget *remotter_login_prefs_new(void)
{
	TRACE_CALL(__func__);
	LoginPrefs *lp = g_new0(LoginPrefs, 1);
	GtkWidget *box, *grid, *label, *stack, *switcher;
	gint i;

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 18);
	g_object_set_data_full(G_OBJECT(box), "remotter-login-prefs", lp, g_free);

	/* RDP login: in Remotter, or on the Windows login screen */
	gtk_box_pack_start(GTK_BOX(box), heading_label(_("RDP login")), FALSE, FALSE, 0);
	grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	label = grid_label(_("Enter the RDP login in Remotter"));
	gtk_widget_set_hexpand(label, TRUE);
	gtk_grid_attach(GTK_GRID(grid), label, 0, 0, 1, 1);
	lp->login_in_app = gtk_switch_new();
	gtk_widget_set_valign(lp->login_in_app, GTK_ALIGN_CENTER);
	gtk_switch_set_active(GTK_SWITCH(lp->login_in_app), remmina_pref.remotter_rdp_login_in_app);
	gtk_grid_attach(GTK_GRID(grid), lp->login_in_app, 1, 0, 1, 1);
	gtk_box_pack_start(GTK_BOX(box), grid, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box),
			   wrapped_label(_("On: Remotter asks for the user name and password (or uses the default RDP "
					   "user below) and logs in before the desktop appears.\n"
					   "Off: RDP connections open the server’s own Windows login screen, and the "
					   "default RDP user is not used. A user name and password saved in a connection "
					   "are still sent. NLA is turned off for this, so a server that only allows "
					   "connections with Network Level Authentication refuses them: the error "
					   "report says so."), TRUE),
			   FALSE, FALSE, 0);

	/* Certificates */
	grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_widget_set_margin_top(grid, 10);
	label = grid_label(_("Accept RDP server certificates without asking"));
	gtk_widget_set_hexpand(label, TRUE);
	gtk_grid_attach(GTK_GRID(grid), label, 0, 0, 1, 1);
	lp->ignore_certificate = gtk_switch_new();
	gtk_widget_set_valign(lp->ignore_certificate, GTK_ALIGN_CENTER);
	gtk_switch_set_active(GTK_SWITCH(lp->ignore_certificate), remmina_pref.remotter_rdp_ignore_certificate);
	gtk_grid_attach(GTK_GRID(grid), lp->ignore_certificate, 1, 0, 1, 1);
	gtk_box_pack_start(GTK_BOX(box), grid, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box),
			   wrapped_label(_("On: RDP connections skip the certificate check, so there is no “Accept "
					   "certificate?” question, also when a server’s certificate changed (for "
					   "example after the VPS was reinstalled). The connection is still encrypted, "
					   "but Remotter no longer warns if someone in between pretends to be the server."), TRUE),
			   FALSE, FALSE, 0);

	/* Default user */
	label = heading_label(_("Default user"));
	gtk_widget_set_margin_top(label, 18);
	gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box),
			   wrapped_label(_("Quick Connect and History log in with these details, one set per protocol. "
					   "If the server refuses them, Remotter asks as usual. Saved connections keep their own."), TRUE),
			   FALSE, FALSE, 0);

	stack = gtk_stack_new();
	switcher = gtk_stack_switcher_new();
	gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
	gtk_widget_set_halign(switcher, GTK_ALIGN_START);
	gtk_widget_set_margin_top(switcher, 4);
	gtk_box_pack_start(GTK_BOX(box), switcher, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), stack, FALSE, FALSE, 0);

	for (i = 0; protocols[i]; i++) {
		GtkWidget *child;

		/* Only protocols that are there */
		if (!remmina_plugin_manager_get_plugin(REMMINA_PLUGIN_TYPE_PROTOCOL, protocols[i]))
			continue;
		lp->pages[i].protocol = protocols[i];
		child = page_new(&lp->pages[i]);
		if (g_strcmp0(protocols[i], "RDP") == 0) {
			GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);

			lp->rdp_note = wrapped_label(_("Not used while “Enter the RDP login in Remotter” is off."), FALSE);
			gtk_widget_set_no_show_all(lp->rdp_note, TRUE);
			gtk_box_pack_start(GTK_BOX(vbox), lp->rdp_note, FALSE, FALSE, 0);
			gtk_box_pack_start(GTK_BOX(vbox), child, FALSE, FALSE, 0);
			child = vbox;
		}
		gtk_stack_add_titled(GTK_STACK(stack), child, protocols[i], protocols[i]);
	}

	g_signal_connect(lp->login_in_app, "notify::active", G_CALLBACK(login_in_app_on_notify), lp);
	login_in_app_sync(lp);
	gtk_widget_show_all(box);
	return box;
}

void remotter_login_prefs_save(GtkWidget *page)
{
	TRACE_CALL(__func__);
	LoginPrefs *lp = page ? g_object_get_data(G_OBJECT(page), "remotter-login-prefs") : NULL;
	gint i;

	if (!lp || lp->saved)
		return;
	lp->saved = TRUE;
	remmina_pref.remotter_rdp_login_in_app = gtk_switch_get_active(GTK_SWITCH(lp->login_in_app));
	remmina_pref.remotter_rdp_ignore_certificate = gtk_switch_get_active(GTK_SWITCH(lp->ignore_certificate));
	for (i = 0; protocols[i]; i++)
		if (lp->pages[i].protocol)
			page_save(&lp->pages[i]);
}
