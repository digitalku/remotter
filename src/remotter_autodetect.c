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
#include "remotter_autodetect.h"
#include "remmina_log.h"
#include "remmina/remmina_trace_calls.h"

/* Overridable for testing */
#ifndef RDP_DEFAULT_PORT
#define RDP_DEFAULT_PORT 3389
#endif
#ifndef VNC_DEFAULT_PORT
#define VNC_DEFAULT_PORT 5900
#endif
/* Seconds for connecting, and again for the answer */
#define PROBE_TIMEOUT 5

typedef enum {
	PROBE_PENDING,
	PROBE_RDP,
	PROBE_VNC,
	PROBE_OTHER,    /* something answered, neither RDP nor VNC */
	PROBE_CLOSED    /* refused, timed out, unreachable */
} ProbeResult;

typedef struct _Detect Detect;

typedef struct {
	Detect *		d;
	guint16			port;
	ProbeResult		result;
	gchar *			why;    /* for the note */
	GSocketClient *		client;
	GSocketConnection *	conn;
	guint8			buf[16];
} Probe;

struct _Detect {
	gchar *			address;
	gchar *			host;
	gboolean		port_given;
	Probe			probes[2];
	gint			nprobes;
	gint			pending;
	gboolean		done;
	GCancellable *		cancel;         /* the caller's */
	GCancellable *		stop;           /* ours: the answer is known */
	gulong			cancel_id;
	RemotterAutodetectFunc	func;
	gpointer		user_data;
};

/* X.224 Connection Request with an RDP Negotiation Request for TLS and NLA,
 * as every RDP client sends it first */
static const guint8 x224_cr[] = {
	0x03, 0x00, 0x00, 0x13,                         /* TPKT, 19 bytes */
	0x0e, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00,       /* X.224 CR */
	0x01, 0x00, 0x08, 0x00, 0x03, 0x00, 0x00, 0x00  /* RDP_NEG_REQ: TLS|HYBRID */
};

static void detect_free(Detect *d)
{
	gint i;

	for (i = 0; i < d->nprobes; i++) {
		g_free(d->probes[i].why);
		g_clear_object(&d->probes[i].conn);
		g_clear_object(&d->probes[i].client);
	}
	if (d->cancel && d->cancel_id)
		g_cancellable_disconnect(d->cancel, d->cancel_id);
	g_clear_object(&d->cancel);
	g_clear_object(&d->stop);
	g_free(d->address);
	g_free(d->host);
	g_free(d);
}

/* "host:port", with brackets for an IPv6 address */
static gchar *host_with_port(const gchar *host, guint16 port)
{
	if (strchr(host, ':'))
		return g_strdup_printf("[%s]:%u", host, port);
	return g_strdup_printf("%s:%u", host, port);
}

static const gchar *result_text(Probe *p)
{
	switch (p->result) {
	case PROBE_RDP: return _("answered as RDP");
	case PROBE_VNC: return _("answered as VNC");
	case PROBE_OTHER: return _("something answered, but not RDP or VNC");
	default: return p->why ? p->why : _("no answer");
	}
}

static void finish(Detect *d, const gchar *protocol, gchar *server, gchar *note)
{
	if (d->done) {
		g_free(server);
		g_free(note);
		return;
	}
	d->done = TRUE;
	g_cancellable_cancel(d->stop);  /* the other probe is not needed */
	REMMINA_DEBUG("Auto: %s, %s (%s)", protocol, server, note);
	if (!(d->cancel && g_cancellable_is_cancelled(d->cancel)))
		d->func(protocol, server, note, d->user_data);
	g_free(server);
	g_free(note);
}

/* Decide as soon as the answer is known */
static void decide(Detect *d)
{
	Probe *a = &d->probes[0], *b = &d->probes[1];

	if (d->done)
		return;

	if (d->port_given) {
		if (a->result == PROBE_PENDING)
			return;
		if (a->result == PROBE_VNC)
			finish(d, "VNC", g_strdup(d->address),
			       g_strdup_printf(_("port %u answered as VNC"), a->port));
		else if (a->result == PROBE_RDP)
			finish(d, "RDP", g_strdup(d->address),
			       g_strdup_printf(_("port %u answered as RDP"), a->port));
		else
			finish(d, "RDP", g_strdup(d->address),
			       g_strdup_printf(_("no RDP or VNC server answered on port %u (%s), so RDP was tried"),
					       a->port, result_text(a)));
		return;
	}

	/* No port: RDP on 3389 decides at once; otherwise wait for both */
	if (a->result == PROBE_RDP) {
		finish(d, "RDP", g_strdup(d->address),
		       g_strdup_printf(_("port %u answered as RDP"), a->port));
		return;
	}
	if (a->result == PROBE_PENDING || b->result == PROBE_PENDING)
		return;
	if (b->result == PROBE_VNC)
		finish(d, "VNC", g_strdup(d->address),
		       g_strdup_printf(_("port %u answered as VNC (port %u: %s)"),
				       b->port, a->port, result_text(a)));
	else if (a->result == PROBE_VNC)
		finish(d, "VNC", host_with_port(d->host, a->port),
		       g_strdup_printf(_("port %u answered as VNC"), a->port));
	else if (b->result == PROBE_RDP)
		finish(d, "RDP", host_with_port(d->host, b->port),
		       g_strdup_printf(_("port %u answered as RDP (port %u: %s)"),
				       b->port, a->port, result_text(a)));
	else
		finish(d, "RDP", g_strdup(d->address),
		       g_strdup_printf(_("no RDP or VNC server answered (port %u: %s; port %u: %s), so RDP was tried"),
				       a->port, result_text(a), b->port, result_text(b)));
}

static void probe_done(Probe *p, ProbeResult result, const GError *error)
{
	Detect *d = p->d;

	p->result = result;
	if (error && !p->why)
		p->why = g_strdup(error->message);
	if (p->conn)
		g_io_stream_close(G_IO_STREAM(p->conn), NULL, NULL);
	decide(d);
	if (--d->pending == 0) {
		/* Cancelled before an answer: nothing was reported */
		if (!d->done)
			d->done = TRUE;
		detect_free(d);
	}
}

static void on_read(GObject *source, GAsyncResult *res, gpointer data)
{
	Probe *p = data;
	GError *error = NULL;
	gssize n = g_input_stream_read_finish(G_INPUT_STREAM(source), res, &error);

	if (n < 0) {
		probe_done(p, PROBE_OTHER, error);
		g_error_free(error);
		return;
	}
	if (n >= 3 && memcmp(p->buf, "RFB", 3) == 0)
		probe_done(p, PROBE_VNC, NULL);
	else if (n >= 2 && p->buf[0] == 0x03 && p->buf[1] == 0x00)
		probe_done(p, PROBE_RDP, NULL);
	else
		probe_done(p, PROBE_OTHER, NULL);
}

static void on_written(GObject *source, GAsyncResult *res, gpointer data)
{
	Probe *p = data;
	GError *error = NULL;

	if (!g_output_stream_write_all_finish(G_OUTPUT_STREAM(source), res, NULL, &error)) {
		/* A VNC server may already have sent its greeting */
		g_clear_error(&error);
	}
	g_input_stream_read_async(g_io_stream_get_input_stream(G_IO_STREAM(p->conn)),
				  p->buf, sizeof(p->buf), G_PRIORITY_DEFAULT, p->d->stop, on_read, p);
}

static void on_connected(GObject *source, GAsyncResult *res, gpointer data)
{
	Probe *p = data;
	GError *error = NULL;

	p->conn = g_socket_client_connect_finish(G_SOCKET_CLIENT(source), res, &error);
	if (!p->conn) {
		probe_done(p, PROBE_CLOSED, error);
		g_error_free(error);
		return;
	}
	g_output_stream_write_all_async(g_io_stream_get_output_stream(G_IO_STREAM(p->conn)),
					x224_cr, sizeof(x224_cr), G_PRIORITY_DEFAULT, p->d->stop, on_written, p);
}

static void on_caller_cancelled(GCancellable *cancel, gpointer data)
{
	Detect *d = data;

	g_cancellable_cancel(d->stop);
}

static void probe_start(Detect *d, guint16 port)
{
	Probe *p = &d->probes[d->nprobes++];
	GSocketConnectable *addr;

	p->d = d;
	p->port = port;
	p->result = PROBE_PENDING;
	p->client = g_socket_client_new();
	g_socket_client_set_timeout(p->client, PROBE_TIMEOUT);
	addr = g_network_address_new(d->host, port);
	d->pending++;
	g_socket_client_connect_async(p->client, addr, d->stop, on_connected, p);
	g_object_unref(addr);
}

void remotter_autodetect_start(const gchar *address, GCancellable *cancel,
			       RemotterAutodetectFunc func, gpointer user_data)
{
	TRACE_CALL(__func__);
	Detect *d = g_new0(Detect, 1);
	GSocketConnectable *parsed;
	GError *error = NULL;
	guint16 port;

	d->address = g_strdup(address);
	d->func = func;
	d->user_data = user_data;
	d->stop = g_cancellable_new();
	if (cancel) {
		d->cancel = g_object_ref(cancel);
		d->cancel_id = g_cancellable_connect(cancel, G_CALLBACK(on_caller_cancelled), d, NULL);
	}

	parsed = g_network_address_parse(address, 0, &error);
	if (!parsed) {
		/* Let RDP try it, and its error report say what is wrong */
		gchar *note = g_strdup_printf(_("the address could not be read (%s), so RDP was tried"),
					      error ? error->message : "?");
		g_clear_error(&error);
		finish(d, "RDP", g_strdup(address), note);
		detect_free(d);
		return;
	}
	d->host = g_strdup(g_network_address_get_hostname(G_NETWORK_ADDRESS(parsed)));
	port = g_network_address_get_port(G_NETWORK_ADDRESS(parsed));
	g_object_unref(parsed);

	if (port) {
		d->port_given = TRUE;
		probe_start(d, port);
	} else {
		probe_start(d, RDP_DEFAULT_PORT);
		probe_start(d, VNC_DEFAULT_PORT);
	}
}
