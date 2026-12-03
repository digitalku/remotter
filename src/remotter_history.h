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

/*
 * Quick connect history.
 *
 * Every Quick Connect is remembered, one entry per protocol and server, in
 * $XDG_DATA_HOME/remotter/quickconnect-history.ini: when it was last used,
 * how many times, and the resolution it used. The main window's History tab
 * lists it, newest first. No user names or passwords are kept here.
 */

#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define REMOTTER_HISTORY_MAX 200

typedef struct {
	gchar *	protocol;
	gchar *	server;
	gint64	last_used;      /* Unix time, seconds */
	gint	count;
	gint	resolution_mode;
	gint	resolution_width;
	gint	resolution_height;
} RemotterHistoryEntry;

/* Record a connection: a new entry, or the existing one moved to the top. */
void remotter_history_add(const gchar *protocol, const gchar *server,
			  gint resolution_mode, gint resolution_width, gint resolution_height);

/* All entries, newest first. Free with remotter_history_free(). */
GList *remotter_history_load(void);

void remotter_history_remove(const gchar *protocol, const gchar *server);
void remotter_history_clear(void);

void remotter_history_entry_free(RemotterHistoryEntry *entry);
void remotter_history_free(GList *entries);

G_END_DECLS
