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
 * Quick Connect's "Auto" protocol: find out whether an address is an RDP or
 * a VNC server before connecting.
 *
 * A VNC server speaks first ("RFB 003.008\n"); an RDP server answers an
 * X.224 Connection Request with a TPKT packet (03 00 ...). Each probe opens
 * a TCP connection, sends that request and looks at the first bytes back.
 *
 * Without a port, 3389 (RDP) and 5900 (VNC) are probed at the same time;
 * RDP on 3389 wins. With a port, only that port is probed. When nothing
 * answers as RDP or VNC the result is RDP, so the usual RDP error report
 * shows what went wrong, with a note saying what the probes found.
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* protocol is "RDP" or "VNC"; server is the address to connect to (the
 * typed address, with a port added when the protocol answered on the other
 * protocol's default port); note says what was found, for the error report.
 * Not called when cancel was cancelled. */
typedef void (*RemotterAutodetectFunc)(const gchar *protocol, const gchar *server,
				       const gchar *note, gpointer user_data);

void remotter_autodetect_start(const gchar *address, GCancellable *cancel,
			       RemotterAutodetectFunc func, gpointer user_data);

G_END_DECLS
