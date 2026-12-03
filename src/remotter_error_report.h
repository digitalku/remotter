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
 * Connection error reports.
 *
 * A protocol plugin's error message is "<headline>\n\n<technical details>"
 * (the RDP plugin's details come from plugins/rdp/rdp_errors.c; other
 * plugins give a headline only). The report adds what the core knows about
 * the connection: when, which profile, server, user, protocol, SSH tunnel,
 * resolution and this machine. It is shown in full, copied with one click,
 * and appended to $XDG_DATA_HOME/remotter/connection-errors.log.
 * Passwords never go in a report.
 */

#pragma once

#include <gtk/gtk.h>
#include "remmina_file.h"

G_BEGIN_DECLS

/* The headline of a plugin message: the text before its first blank line.
 * Free with g_free(). */
gchar *remotter_error_headline(const gchar *message);

/* The whole report for message, about the connection described by file
 * (which may be NULL). Free with g_free(). */
gchar *remotter_error_report_build(RemminaFile *file, const gchar *message);

/* Append a report to the error log; failures are only printed. */
void remotter_error_report_save(const gchar *report);

/* Where remotter_error_report_save() writes. Free with g_free(). */
gchar *remotter_error_report_log_path(void);

/* A modal dialog with the headline, the report and a Copy button, for
 * errors that happen before a connection window exists. */
void remotter_error_dialog_run(GtkWindow *parent, RemminaFile *file, const gchar *message);

G_END_DECLS
