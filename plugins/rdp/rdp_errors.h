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
 * Detailed RDP error reports.
 *
 * FreeRDP's own log (WLog) says far more about a failed connection than its
 * error code: the TLS alert, the protocol the server asked for, the NLA
 * step that failed. remotter_rdp_log_capture_install() keeps the most recent
 * lines of that log in memory, still printing them on stderr, and
 * remotter_rdp_error_details() puts them in the error message together with
 * the error codes, the connection settings and what to check next.
 */

#pragma once

#include <glib.h>
#include "rdp_plugin.h"

G_BEGIN_DECLS

/* Route FreeRDP's root logger through Remotter, once, at plugin load.
 * Does nothing when WLOG_APPENDER is set in the environment. */
void remotter_rdp_log_capture_install(void);

/* A position in the captured log: lines after it belong to the attempt that
 * took the mark. */
guint64 remotter_rdp_log_mark(void);

/* The technical part of an error report, to be appended to the one-line
 * message. last_error is freerdp_get_last_error(); the server's error info,
 * the settings and the log since rfi->remotter_log_mark are read from rfi. */
gchar *remotter_rdp_error_details(rfContext *rfi, UINT32 last_error);

/* TRUE when the server ended the session for a reason that is not an error
 * the user should see (they logged off, or disconnected from Windows). */
gboolean remotter_rdp_errinfo_is_benign(UINT32 errinfo);

G_END_DECLS
