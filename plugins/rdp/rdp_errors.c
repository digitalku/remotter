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

#include "rdp_errors.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib/gi18n-lib.h>
#include <freerdp/error.h>
#include <freerdp/freerdp.h>
#include <freerdp/settings.h>
#include <winpr/wlog.h>

#include "remmina/plugin.h"

/* Lines of FreeRDP's log kept in memory, across all connections */
#define LOG_KEEP_LINES 400
/* Lines of it shown in one report */
#define LOG_REPORT_LINES 60

/* MS-RDPBCGR 2.2.1.1.1 requestedProtocols, not in FreeRDP's public headers */
#define RT_PROTOCOL_SSL 0x00000001
#define RT_PROTOCOL_HYBRID 0x00000002
#define RT_PROTOCOL_RDSTLS 0x00000004
#define RT_PROTOCOL_HYBRID_EX 0x00000008
#define RT_PROTOCOL_RDSAAD 0x00000010

typedef struct {
	guint64 seq;
	gchar *line;
} LogLine;

static GMutex log_mutex;
static GQueue log_lines = G_QUEUE_INIT;
static guint64 log_seq = 0;
static gboolean log_installed = FALSE;

static const char *level_name(DWORD level)
{
	switch (level) {
	case WLOG_TRACE: return "TRACE";
	case WLOG_DEBUG: return "DEBUG";
	case WLOG_INFO: return "INFO";
	case WLOG_WARN: return "WARN";
	case WLOG_ERROR: return "ERROR";
	case WLOG_FATAL: return "FATAL";
	default: return "?";
	}
}

static BOOL remotter_rdp_log_message(const wLogMessage *msg)
{
	GDateTime *now;
	gchar *stamp, *line;
	LogLine *l;

	if (!msg || msg->Type != WLOG_MESSAGE_TEXT)
		return TRUE;

	/* What the console appender would have printed */
	fprintf(stderr, "%s%s\n", msg->PrefixString ? msg->PrefixString : "",
		msg->TextString ? msg->TextString : "");

	now = g_date_time_new_now_local();
	stamp = g_date_time_format(now, "%H:%M:%S.%f");
	g_date_time_unref(now);
	/* %f is microseconds; milliseconds are enough */
	if (stamp && strlen(stamp) > 12)
		stamp[12] = '\0';

	line = g_strdup_printf("%s %-5s %s: %s", stamp ? stamp : "", level_name(msg->Level),
			       msg->FunctionName ? msg->FunctionName : "?",
			       msg->TextString ? msg->TextString : "");
	g_free(stamp);

	l = g_new(LogLine, 1);
	l->line = line;

	g_mutex_lock(&log_mutex);
	l->seq = ++log_seq;
	g_queue_push_tail(&log_lines, l);
	while (g_queue_get_length(&log_lines) > LOG_KEEP_LINES) {
		LogLine *old = g_queue_pop_head(&log_lines);
		g_free(old->line);
		g_free(old);
	}
	g_mutex_unlock(&log_mutex);

	return TRUE;
}

void remotter_rdp_log_capture_install(void)
{
	wLog *root;
	wLogAppender *appender;
	wLogCallbacks callbacks = { 0 };

	if (log_installed)
		return;
	/* Someone asked for a particular appender (a file, journald): leave it */
	if (g_getenv("WLOG_APPENDER"))
		return;

	root = WLog_GetRoot();
	if (!root)
		return;
	if (!WLog_SetLogAppenderType(root, WLOG_APPENDER_CALLBACK))
		return;
	appender = WLog_GetLogAppender(root);
	callbacks.message = remotter_rdp_log_message;
	if (!appender || !WLog_ConfigureAppender(appender, "callbacks", &callbacks)) {
		/* Back to the console, so nothing is lost */
		if (!WLog_SetLogAppenderType(root, WLOG_APPENDER_CONSOLE))
			g_warning("Remotter: could not restore FreeRDP's console log");
		return;
	}
	log_installed = TRUE;
}

guint64 remotter_rdp_log_mark(void)
{
	guint64 m;

	g_mutex_lock(&log_mutex);
	m = log_seq;
	g_mutex_unlock(&log_mutex);
	return m;
}

static void append_log_since(GString *out, guint64 mark)
{
	GList *it;
	guint n = 0, skip = 0, total = 0;

	g_mutex_lock(&log_mutex);
	for (it = log_lines.head; it; it = it->next)
		if (((LogLine *)it->data)->seq > mark)
			total++;
	if (total > LOG_REPORT_LINES)
		skip = total - LOG_REPORT_LINES;
	if (skip)
		g_string_append_printf(out, "  … %u earlier lines left out\n", skip);
	for (it = log_lines.head; it; it = it->next) {
		LogLine *l = it->data;
		if (l->seq <= mark)
			continue;
		if (skip) {
			skip--;
			continue;
		}
		g_string_append_printf(out, "  %s\n", l->line);
		n++;
	}
	g_mutex_unlock(&log_mutex);

	if (n == 0) {
		if (log_installed)
			g_string_append(out, _("  (FreeRDP logged nothing for this attempt)\n"));
		else
			g_string_append(out, _("  (not captured: WLOG_APPENDER is set, see the terminal)\n"));
	}
}

gboolean remotter_rdp_errinfo_is_benign(UINT32 errinfo)
{
	switch (errinfo) {
	case ERRINFO_SUCCESS:
	case ERRINFO_RPC_INITIATED_DISCONNECT:
	case ERRINFO_RPC_INITIATED_LOGOFF:
	case ERRINFO_RPC_INITIATED_DISCONNECT_BY_USER:
	case ERRINFO_LOGOFF_BY_USER:
		return TRUE;
	default:
		return FALSE;
	}
}

static void append_protocols(GString *out, UINT32 p)
{
	gboolean any = FALSE;

#define ADD(flag, name) if (p & (flag)) { g_string_append_printf(out, "%s%s", any ? " + " : "", name); any = TRUE; }
	ADD(RT_PROTOCOL_SSL, "TLS");
	ADD(RT_PROTOCOL_HYBRID, "NLA/CredSSP");
	ADD(RT_PROTOCOL_RDSTLS, "RDSTLS");
	ADD(RT_PROTOCOL_HYBRID_EX, "NLA-EX");
	ADD(RT_PROTOCOL_RDSAAD, "RDS-AAD");
#undef ADD
	if (!any)
		g_string_append(out, "Standard RDP security");
	g_string_append_printf(out, " (0x%08X)", p);
}

static const gchar *yes_no(BOOL b)
{
	return b ? _("yes") : _("no");
}

/* What to look at next, for the errors customer service meets most */
/* Remotter: an OpenSSL protocol version number as "1.0" … "1.3" (callers
 * handle 0, which means no limit). */
static const gchar *tls_version_name(UINT16 v)
{
	switch (v) {
	case 0x0300: return "SSL 3.0";
	case 0x0301: return "1.0";
	case 0x0302: return "1.1";
	case 0x0303: return "1.2";
	case 0x0304: return "1.3";
	default: return _("unknown");
	}
}

static void append_hints(GString *out, UINT32 e, UINT32 errinfo, rdpSettings *settings, gboolean windows_login,
			 CONNECTION_STATE state, gboolean in_session)
{
	UINT32 type = e & 0xFFFF;
	UINT32 cls = (e >> 16) & 0xFFFF;
	const gchar *host = freerdp_settings_get_string(settings, FreeRDP_ServerHostname);
	UINT32 port = freerdp_settings_get_uint32(settings, FreeRDP_ServerPort);
	GString *h = g_string_new(NULL);

	if (cls == FREERDP_ERROR_CONNECT_CLASS) {
		switch (type) {
		case ERRCONNECT_DNS_ERROR:
		case ERRCONNECT_DNS_NAME_NOT_FOUND:
			g_string_append_printf(h, _("- The name “%s” could not be resolved. Check its spelling, or connect to the IP address.\n"), host ? host : "");
			break;
		case ERRCONNECT_CONNECT_FAILED:
		case ERRCONNECT_CONNECT_TRANSPORT_FAILED:
			/* Remotter: past negotiation, the server did accept: it closed
			 * the connection later, which needs other hints */
			if (in_session) {
				g_string_append_printf(h, _("- The connection to %s port %u was lost during the session: the network dropped, or the server closed it.\n"),
						       host ? host : "", port);
				g_string_append(h, _("- Connect again. If it keeps happening, check the network to the VPS and the VPS’s Event Viewer: Applications and Services Logs → Microsoft → Windows → RemoteDesktopServices-RdpCoreTS.\n"));
				break;
			}
			if (state > CONNECTION_STATE_NEGO) {
				g_string_append_printf(h, _("- The server on %s port %u accepted the connection, then closed it while the session was being set up (stage: %s).\n"),
						       host ? host : "", port, freerdp_state_string(state));
				if (windows_login)
					g_string_append(h, _("- “Enter the RDP login in Remotter” is off (Preferences → Login), so this connection had no NLA and no user name or password. "
							     "Some servers close such connections: turn the option on and connect again.\n"));
				g_string_append(h, _("- Connect again: a server that is busy, still starting, or restarting Remote Desktop Services drops new connections for a moment.\n"));
				g_string_append(h, _("- If it keeps happening, the VPS’s Event Viewer says why it closed the connection: Applications and Services Logs → Microsoft → Windows → RemoteDesktopServices-RdpCoreTS.\n"));
				break;
			}
			g_string_append_printf(h, _("- Nothing accepted a connection on %s port %u.\n"), host ? host : "", port);
			g_string_append(h, _("- Check that the VPS is running (console in the panel), that the RDP port is right (3389 unless it was changed), and that no firewall blocks it.\n"));
			g_string_append(h, _("- On the VPS: Remote Desktop must be allowed (System Properties → Remote) and the “TermService” service running.\n"));
			break;
		case ERRCONNECT_TLS_CONNECT_FAILED:
		{
			/* Remotter: Windows 7 / 2008 R2 without the TLS 1.2 update need
			 * both level 0 and TLS 1.0; say which of the two is missing */
			UINT32 level = freerdp_settings_get_uint32(settings, FreeRDP_TlsSecLevel);
			UINT16 minv = freerdp_settings_get_uint16(settings, FreeRDP_TLSMinVersion);
			g_string_append(h, _("- The TLS handshake failed. Windows 7 / Server 2008 R2 without the TLS 1.2 update only speak TLS 1.0: that needs TLS Security Level 0 (Remotter’s default), and then Remotter allows TLS 1.0.\n"));
			if (level != 0)
				g_string_append_printf(h, _("- This profile sets TLS Security Level %u, which refuses TLS 1.0: set it to Default in the profile’s Advanced tab.\n"), level);
			else if (minv > 0x0301)
				g_string_append_printf(h, _("- The lowest TLS version allowed was %s, so a server that only speaks TLS 1.0 cannot connect.\n"), tls_version_name(minv));
			else
				g_string_append(h, _("- TLS 1.0 was allowed, so the server refused for another reason: “unsupported protocol” in the log means it offers none of the versions above; “handshake failure” or a reset often means its RDP certificate is broken (System log on the VPS: Schannel event 36870).\n"));
			g_string_append(h, _("- Then try “Security protocol negotiation” = RDP in the profile’s Advanced tab (a server that requires NLA refuses it).\n"));
			g_string_append(h, _("- On the VPS, installing the Windows 7 TLS 1.2 update (KB3080079) fixes this for every client.\n"));
		}
			g_string_append(h, _("- The FreeRDP log below names the TLS error (for example “unsupported protocol” or “handshake failure”).\n"));
			break;
		case ERRCONNECT_SECURITY_NEGO_CONNECT_FAILED:
			g_string_append(h, _("- Client and server could not agree on a security protocol. Set “Security protocol negotiation” in the profile to RDP, TLS or NLA and try each.\n"));
			g_string_append(h, _("- A server that requires NLA refuses RDP and TLS; one with NLA turned off refuses NLA.\n"));
			break;
		case ERRCONNECT_AUTHENTICATION_FAILED:
		case ERRCONNECT_LOGON_FAILURE:
			g_string_append(h, _("- The user name or password was refused. Check both, and the domain (leave it empty for a local account).\n"));
			break;
		case ERRCONNECT_INSUFFICIENT_PRIVILEGES:
		case ERRCONNECT_LOGON_TYPE_NOT_GRANTED:
			g_string_append(h, _("- The account may not log in over Remote Desktop: add it to “Remote Desktop Users” or Administrators on the VPS.\n"));
			break;
		case ERRCONNECT_MCS_CONNECT_INITIAL_ERROR:
			g_string_append(h, _("- The server refused the session settings. Try a lower colour depth (16 or 24 bit) and turn GFX/AVC off.\n"));
			break;
		case ERRCONNECT_CONNECT_CANCELLED:
			g_string_append(h, _("- The server asked for a user name and password (NLA) and the login prompt was cancelled. Connect again and enter them.\n"));
			g_string_append(h, _("- To skip the prompt for Quick Connect, set a user for RDP in Preferences → Login → Default user.\n"));
			break;
		case ERRCONNECT_ACTIVATION_TIMEOUT:
			g_string_append(h, _("- The server took too long to start the session. It may be overloaded or still booting: try again in a minute.\n"));
			break;
		default:
			break;
		}
	}

	/* Remotter: the Windows login screen turns NLA off, which servers that
	 * require NLA refuse during negotiation */
#ifndef ERRCONNECT_HYBRID_REQUIRED_BY_SERVER
#define ERRCONNECT_HYBRID_REQUIRED_BY_SERVER 0x0000001E /* FreeRDP 3.31 */
#endif
	if (cls == FREERDP_ERROR_CONNECT_CLASS &&
	    (type == ERRCONNECT_HYBRID_REQUIRED_BY_SERVER || type == ERRCONNECT_SECURITY_NEGO_CONNECT_FAILED)) {
		if (windows_login)
			g_string_append(h, _("- “Enter the RDP login in Remotter” is off (Preferences → Login), so Remotter "
					     "opens the Windows login screen without NLA. "
					     "This server only allows connections with Network Level Authentication: "
					     "turn the option on and connect again, or on the VPS untick “Allow connections only from "
					     "computers running Remote Desktop with Network Level Authentication” (System Properties → Remote).\n"));
		else if (type == ERRCONNECT_HYBRID_REQUIRED_BY_SERVER)
			g_string_append(h, _("- This server only allows connections with Network Level Authentication. "
					     "Set “Security protocol negotiation” in the profile’s Advanced tab to automatic or NLA.\n"));
	}

	switch (errinfo) {
	case ERRINFO_DISCONNECTED_BY_OTHER_CONNECTION:
		g_string_append(h, _("- Someone else connected to this server and took over the session. Desktop Windows (7, 10, 11) allow one session at a time.\n"));
		break;
	case ERRINFO_IDLE_TIMEOUT:
		g_string_append(h, _("- The server’s idle time limit ended the session.\n"));
		break;
	case ERRINFO_LOGON_TIMEOUT:
		g_string_append(h, _("- The server’s logon time limit was reached before logging in.\n"));
		break;
	case ERRINFO_SERVER_DENIED_CONNECTION:
	case ERRINFO_SERVER_INSUFFICIENT_PRIVILEGES:
		g_string_append(h, _("- The server refused this user. Check that it is in “Remote Desktop Users” and that the server allows remote connections.\n"));
		break;
	case ERRINFO_OUT_OF_MEMORY:
		g_string_append(h, _("- The server ran out of memory. Check the VPS’s RAM use in the panel.\n"));
		break;
	default:
		if (errinfo >= 0x100 && errinfo <= 0x10F)
			g_string_append(h, _("- A Remote Desktop licensing problem on the server (RD Licensing / grace period).\n"));
		break;
	}

	if (h->len) {
		g_string_append(out, _("\nWhat to check:\n"));
		g_string_append(out, h->str);
	}
	g_string_free(h, TRUE);
}

gchar *remotter_rdp_error_details(rfContext *rfi, UINT32 e)
{
	rdpContext *context = &rfi->clientContext.context;
	rdpSettings *settings = context->settings;
	RemminaFile *remminafile = remmina_plugin_service->protocol_plugin_get_file(rfi->protocol_widget);
	GString *out = g_string_new(NULL);
	UINT32 errinfo = context->instance ? freerdp_error_info(context->instance) : 0;
	/* Remotter: how far the connection got. FreeRDP's own state is back to
	 * INITIAL after a failed freerdp_connect(), so the furthest state seen
	 * through its StateChanged event (rdp_plugin.c) counts too. */
	CONNECTION_STATE state = freerdp_get_state(context);
	if ((gint)state < g_atomic_int_get(&rfi->remotter_max_state))
		state = (CONNECTION_STATE)g_atomic_int_get(&rfi->remotter_max_state);
	const gchar *s, *user, *domain, *security;
	int maj = 0, min = 0, rev = 0;

	g_string_append(out, _("RDP connection\n"));

	s = freerdp_settings_get_string(settings, FreeRDP_ServerHostname);
	g_string_append_printf(out, "  %-22s %s:%u\n", _("Server:"), s ? s : "?",
			       freerdp_settings_get_uint32(settings, FreeRDP_ServerPort));

	user = freerdp_settings_get_string(settings, FreeRDP_Username);
	domain = freerdp_settings_get_string(settings, FreeRDP_Domain);
	if (!user || !*user)
		user = remmina_plugin_service->file_get_string(remminafile, "username");
	if (!domain || !*domain)
		domain = remmina_plugin_service->file_get_string(remminafile, "domain");
	g_string_append_printf(out, "  %-22s %s%s%s\n", _("User:"),
			       (domain && *domain) ? domain : "", (domain && *domain) ? "\\" : "",
			       (user && *user) ? user : _("(not given)"));

	if (freerdp_settings_get_bool(settings, FreeRDP_GatewayEnabled)) {
		s = freerdp_settings_get_string(settings, FreeRDP_GatewayHostname);
		g_string_append_printf(out, "  %-22s %s\n", _("RD Gateway:"), s ? s : "?");
	}

	/* Remotter: Preferences → Login */
	g_string_append_printf(out, "  %-22s %s\n", _("Login:"),
			       rfi->remotter_windows_login
			       ? _("Windows login screen (Preferences → Login), NLA off")
			       : _("Remotter asks for the credentials when needed"));

	security = remmina_plugin_service->file_get_string(remminafile, "security");
	g_string_append_printf(out, "  %-22s %s\n", _("Security (profile):"),
			       (security && *security) ? security : _("automatic negotiation"));
	g_string_append_printf(out, "  %-22s RDP=%s TLS=%s NLA=%s EXT=%s %s=%s\n", _("Allowed layers:"),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_RdpSecurity)),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_TlsSecurity)),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_NlaSecurity)),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_ExtSecurity)),
			       _("negotiate"),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_NegotiateSecurityLayer)));
	g_string_append_printf(out, "  %-22s ", _("Requested protocols:"));
	/* FreeRDP fills this in during negotiation: 0 before it means nothing
	 * was sent yet, unless the profile asked for Standard RDP security.
	 * Remotter: past negotiation (state), a 0 was just not kept. */
	if (freerdp_settings_get_uint32(settings, FreeRDP_RequestedProtocols) == 0 &&
	    !rfi->connected && g_strcmp0(security, "rdp") != 0)
		g_string_append(out, state > CONNECTION_STATE_NEGO ? _("(not recorded)") : _("(negotiation did not start)"));
	else
		append_protocols(out, freerdp_settings_get_uint32(settings, FreeRDP_RequestedProtocols));
	g_string_append_printf(out, "\n  %-22s ", _("Server chose:"));
	if (rfi->connected || freerdp_settings_get_uint32(settings, FreeRDP_SelectedProtocol))
		append_protocols(out, freerdp_settings_get_uint32(settings, FreeRDP_SelectedProtocol));
	else
		g_string_append(out, state > CONNECTION_STATE_NEGO ? _("(not recorded)") : _("(negotiation did not finish)"));
	/* Remotter: how far the connection got */
	g_string_append_printf(out, "\n  %-22s %s", _("Stage reached:"), freerdp_state_string(state));
	g_string_append_printf(out, "\n  %-22s %u\n", _("TLS security level:"),
			       freerdp_settings_get_uint32(settings, FreeRDP_TlsSecLevel));
	/* Remotter: the TLS versions FreeRDP was allowed to offer */
	{
		UINT16 minv = freerdp_settings_get_uint16(settings, FreeRDP_TLSMinVersion);
		UINT16 maxv = freerdp_settings_get_uint16(settings, FreeRDP_TLSMaxVersion);
		if (maxv == 0 && minv == 0)
			g_string_append_printf(out, "  %-22s %s\n", _("TLS versions:"), _("any"));
		else if (maxv == 0)
			g_string_append_printf(out, _("  %-22s %s or newer\n"), _("TLS versions:"), tls_version_name(minv));
		else
			g_string_append_printf(out, _("  %-22s %s to %s\n"), _("TLS versions:"),
					       minv ? tls_version_name(minv) : _("any"), tls_version_name(maxv));
	}
	/* Remotter: say where "yes" comes from */
	g_string_append_printf(out, "  %-22s %s%s\n", _("Ignore certificate:"),
			       yes_no(freerdp_settings_get_bool(settings, FreeRDP_IgnoreCertificate)),
			       rfi->remotter_ignore_certificate ? _(" (Preferences → Login)") : "");
	g_string_append_printf(out, "  %-22s %u\n", _("Colour depth:"),
			       freerdp_settings_get_uint32(settings, FreeRDP_ColorDepth));
	g_string_append_printf(out, "  %-22s %ux%u\n", _("Desktop size:"),
			       freerdp_settings_get_uint32(settings, FreeRDP_DesktopWidth),
			       freerdp_settings_get_uint32(settings, FreeRDP_DesktopHeight));

	freerdp_get_version(&maj, &min, &rev);
	g_string_append_printf(out, "  %-22s %s (%d.%d.%d, %s)\n", _("FreeRDP:"),
			       freerdp_get_version_string(), maj, min, rev, freerdp_get_build_revision());

	g_string_append(out, _("\nError codes\n"));
	if (e != FREERDP_ERROR_SUCCESS) {
		const char *name = freerdp_get_last_error_name(e);
		const char *str = freerdp_get_last_error_string(e);
		const char *cat = freerdp_get_last_error_category(e);
		g_string_append_printf(out, "  %-22s 0x%08X %s\n", _("FreeRDP error:"), e, name ? name : "");
		if (str && *str)
			g_string_append_printf(out, "  %-22s %s\n", "", str);
		if (cat && *cat)
			g_string_append_printf(out, "  %-22s %s\n", _("Category:"), cat);
	} else {
		g_string_append_printf(out, "  %-22s %s\n", _("FreeRDP error:"), _("none recorded"));
	}
	if (errinfo != ERRINFO_SUCCESS) {
		const char *name = freerdp_get_error_info_name(errinfo);
		const char *str = freerdp_get_error_info_string(errinfo);
		g_string_append_printf(out, "  %-22s 0x%08X %s\n", _("Server said:"), errinfo, name ? name : "");
		if (str && *str)
			g_string_append_printf(out, "  %-22s %s\n", "", str);
	}
	if (rfi->postconnect_error != REMMINA_POSTCONNECT_ERROR_OK)
		g_string_append_printf(out, "  %-22s %d\n", _("Post-connect error:"), (int)rfi->postconnect_error);

	append_hints(out, e, errinfo, settings, rfi->remotter_windows_login, state, rfi->remotter_in_session);

	g_string_append(out, _("\nFreeRDP log (oldest first)\n"));
	append_log_since(out, rfi->remotter_log_mark);

	return g_string_free(out, FALSE);
}
