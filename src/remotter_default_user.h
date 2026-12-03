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
 * Default user for Quick Connect, one per protocol (RDP, VNC).
 *
 * Each is kept as a hidden profile, $XDG_CONFIG_HOME/remotter/
 * default-user-<protocol>.remmina, so its password goes where every
 * profile's password goes: the desktop keyring through the secret plugin,
 * or encrypted in the file when there is no keyring. Profiles in the data
 * folder are not affected; only Quick Connect (and History) use these.
 * The RDP default user is not used while Preferences → Login → "Enter the
 * RDP login in Remotter" is off.
 */

#pragma once

#include <gtk/gtk.h>
#include "remmina_file.h"

G_BEGIN_DECLS

/* Preferences → Login: "Enter the RDP login in Remotter" and the
 * default user per protocol. remotter_login_prefs_save() stores both
 * (call it once, when Preferences closes; remmina_pref_save() afterwards). */
GtkWidget *remotter_login_prefs_new(void);
void remotter_login_prefs_save(GtkWidget *page);

/* If the protocol's default user is switched on, put its user name, password
 * and (RDP) domain in file. Returns TRUE when something was filled in. */
gboolean remotter_default_user_apply(RemminaFile *file, const gchar *protocol);

/* The default user name and domain for a protocol, when switched on, for
 * filling in a new profile. Either may be set to NULL. Free with g_free(). */
void remotter_default_user_get_names(const gchar *protocol, gchar **username, gchar **domain);

G_END_DECLS
