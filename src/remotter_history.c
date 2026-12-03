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
#include <glib/gstdio.h>
#include "remotter_history.h"
#include "remmina/remmina_trace_calls.h"

static gchar *history_path(void)
{
	return g_build_filename(g_get_user_data_dir(), REMOTTER_DIR_NAME, "quickconnect-history.ini", NULL);
}

/* One group per entry, named "<protocol> <server>" */
static gchar *group_name(const gchar *protocol, const gchar *server)
{
	return g_strdup_printf("%s %s", protocol ? protocol : "", server ? server : "");
}

static GKeyFile *history_open(void)
{
	GKeyFile *kf = g_key_file_new();
	gchar *path = history_path();

	g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL);
	g_free(path);
	return kf;
}

static void history_write(GKeyFile *kf)
{
	gchar *path = history_path();
	gchar *dir = g_path_get_dirname(path);
	gchar *data;
	gsize len;
	GError *err = NULL;

	g_mkdir_with_parents(dir, 0700);
	data = g_key_file_to_data(kf, &len, NULL);
	if (!g_file_set_contents(path, data, len, &err)) {
		g_warning("Remotter: cannot write the quick connect history %s: %s", path, err ? err->message : "?");
		g_clear_error(&err);
	}
	g_free(data);
	g_free(dir);
	g_free(path);
}

static RemotterHistoryEntry *entry_from_group(GKeyFile *kf, const gchar *group)
{
	RemotterHistoryEntry *e;
	gchar *protocol = g_key_file_get_string(kf, group, "protocol", NULL);
	gchar *server = g_key_file_get_string(kf, group, "server", NULL);

	if (!protocol || !server || !*server) {
		g_free(protocol);
		g_free(server);
		return NULL;
	}
	e = g_new0(RemotterHistoryEntry, 1);
	e->protocol = protocol;
	e->server = server;
	e->last_used = g_key_file_get_int64(kf, group, "last_used", NULL);
	e->count = g_key_file_get_integer(kf, group, "count", NULL);
	e->resolution_mode = g_key_file_has_key(kf, group, "resolution_mode", NULL)
			     ? g_key_file_get_integer(kf, group, "resolution_mode", NULL) : -1;
	e->resolution_width = g_key_file_get_integer(kf, group, "resolution_width", NULL);
	e->resolution_height = g_key_file_get_integer(kf, group, "resolution_height", NULL);
	return e;
}

static gint newest_first(gconstpointer a, gconstpointer b)
{
	const RemotterHistoryEntry *ea = a, *eb = b;

	if (ea->last_used == eb->last_used)
		return 0;
	return ea->last_used > eb->last_used ? -1 : 1;
}

void remotter_history_entry_free(RemotterHistoryEntry *entry)
{
	if (!entry)
		return;
	g_free(entry->protocol);
	g_free(entry->server);
	g_free(entry);
}

void remotter_history_free(GList *entries)
{
	g_list_free_full(entries, (GDestroyNotify)remotter_history_entry_free);
}

static GList *load_from(GKeyFile *kf)
{
	gchar **groups = g_key_file_get_groups(kf, NULL);
	GList *list = NULL;
	gint i;

	for (i = 0; groups && groups[i]; i++) {
		RemotterHistoryEntry *e = entry_from_group(kf, groups[i]);
		if (e)
			list = g_list_prepend(list, e);
	}
	g_strfreev(groups);
	return g_list_sort(list, newest_first);
}

GList *remotter_history_load(void)
{
	TRACE_CALL(__func__);
	GKeyFile *kf = history_open();
	GList *list = load_from(kf);

	g_key_file_free(kf);
	return list;
}

void remotter_history_add(const gchar *protocol, const gchar *server,
			  gint resolution_mode, gint resolution_width, gint resolution_height)
{
	TRACE_CALL(__func__);
	GKeyFile *kf;
	gchar *group;
	GList *list, *l;
	gint n;

	if (!protocol || !server || !*server)
		return;

	kf = history_open();
	group = group_name(protocol, server);
	g_key_file_set_string(kf, group, "protocol", protocol);
	g_key_file_set_string(kf, group, "server", server);
	g_key_file_set_int64(kf, group, "last_used", g_get_real_time() / G_USEC_PER_SEC);
	g_key_file_set_integer(kf, group, "count", g_key_file_get_integer(kf, group, "count", NULL) + 1);
	g_key_file_set_integer(kf, group, "resolution_mode", resolution_mode);
	g_key_file_set_integer(kf, group, "resolution_width", resolution_width);
	g_key_file_set_integer(kf, group, "resolution_height", resolution_height);
	g_free(group);

	/* Keep the newest REMOTTER_HISTORY_MAX */
	list = load_from(kf);
	for (l = list, n = 0; l; l = l->next, n++) {
		if (n >= REMOTTER_HISTORY_MAX) {
			RemotterHistoryEntry *e = l->data;
			gchar *g = group_name(e->protocol, e->server);
			g_key_file_remove_group(kf, g, NULL);
			g_free(g);
		}
	}
	remotter_history_free(list);

	history_write(kf);
	g_key_file_free(kf);
}

void remotter_history_remove(const gchar *protocol, const gchar *server)
{
	TRACE_CALL(__func__);
	GKeyFile *kf = history_open();
	gchar *group = group_name(protocol, server);

	g_key_file_remove_group(kf, group, NULL);
	history_write(kf);
	g_free(group);
	g_key_file_free(kf);
}

void remotter_history_clear(void)
{
	TRACE_CALL(__func__);
	gchar *path = history_path();

	g_unlink(path);
	g_free(path);
}
