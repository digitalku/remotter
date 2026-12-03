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
#include "remotter_default_user.h"
#include "remmina/remmina_trace_calls.h"

#define KEY_ENABLED "remotter_use_for_quickconnect"

static const gchar *protocols[] = { "RDP", "VNC", "SSH", NULL };

typedef struct {
	const gchar *	protocol;
	GtkWidget *	enabled;
	GtkWidget *	username;
	GtkWidget *	password;
	GtkWidget *	domain;         /* RDP only */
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

gboolean remotter_default_user_apply(RemminaFile *file, const gchar *protocol)
{
	TRACE_CALL(__func__);
	RemminaFile *d;
	const gchar *s;
	gboolean filled = FALSE;

	if (!file || !protocol)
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
	RemminaFile *d = default_load(protocol);
	const gchar *s;

	if (username)
		*username = NULL;
	if (domain)
		*domain = NULL;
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

/* ---- The dialog ---- */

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

	gtk_label_set_xalign(GTK_LABEL(l), 1.0);
	return l;
}

static GtkWidget *page_new(DefaultUserPage *p)
{
	GtkWidget *grid = gtk_grid_new();
	RemminaFile *d = default_load(p->protocol);
	gint row = 0;

	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_container_set_border_width(GTK_CONTAINER(grid), 12);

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

void remotter_default_user_dialog_show(GtkWindow *parent)
{
	TRACE_CALL(__func__);
	GtkWidget *dialog, *area, *intro, *stack, *switcher;
	DefaultUserPage pages[G_N_ELEMENTS(protocols)];
	gint i;

	memset(pages, 0, sizeof(pages));

	dialog = gtk_dialog_new_with_buttons(_("Default User"), parent,
					     GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
					     _("_Cancel"), GTK_RESPONSE_CANCEL,
					     _("_Save"), GTK_RESPONSE_ACCEPT, NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
	gtk_window_set_default_size(GTK_WINDOW(dialog), 460, -1);
	area = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
	gtk_container_set_border_width(GTK_CONTAINER(area), 12);
	gtk_box_set_spacing(GTK_BOX(area), 10);

	intro = gtk_label_new(_("Quick Connect and History log in with these details, one set per protocol. "
				"If the server refuses them, Remotter asks as usual. Saved connections keep their own."));
	gtk_label_set_line_wrap(GTK_LABEL(intro), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(intro), 55);
	gtk_label_set_xalign(GTK_LABEL(intro), 0.0);
	gtk_box_pack_start(GTK_BOX(area), intro, FALSE, FALSE, 0);

	stack = gtk_stack_new();
	switcher = gtk_stack_switcher_new();
	gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
	gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
	gtk_box_pack_start(GTK_BOX(area), switcher, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(area), stack, TRUE, TRUE, 0);

	for (i = 0; protocols[i]; i++) {
		/* Only protocols that are there */
		if (!remmina_plugin_manager_get_plugin(REMMINA_PLUGIN_TYPE_PROTOCOL, protocols[i]))
			continue;
		pages[i].protocol = protocols[i];
		gtk_stack_add_titled(GTK_STACK(stack), page_new(&pages[i]), protocols[i], protocols[i]);
	}

	gtk_widget_show_all(dialog);
	if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
		for (i = 0; protocols[i]; i++)
			if (pages[i].protocol)
				page_save(&pages[i]);
	}
	gtk_widget_destroy(dialog);
}
