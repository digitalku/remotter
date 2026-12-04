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

/* Remotter: copy and paste of files over the RDP clipboard. See
 * rdp_cliprdr_files.h for the design. */

#include "rdp_cliprdr_files.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <glib/gi18n-lib.h>
#include <glib/gstdio.h>
#include <gio/gio.h>
#include <freerdp/utils/cliprdr_utils.h>
#include <fcntl.h>
#include <unistd.h>
#include <winpr/shell.h>

#include "remmina/plugin.h"

/* Bytes asked for in one FileContents request, as FreeRDP's own clients do */
#define FILES_CHUNK (1024 * 1024)
/* How long to wait for the server's answer to one request */
#define FILES_REPLY_TIMEOUT_SECONDS 30
/* Downloads older than this are removed when the next one starts */
#define FILES_KEEP_SECONDS (60 * 60)
#define FILETIME_TO_UNIX_EPOCH 11644473600ULL

static const char mime_uri_list[] = "text/uri-list";
static const char mime_gnome_copied_files[] = "x-special/gnome-copied-files";
static const char mime_portal_filetransfer[] = "application/vnd.portal.filetransfer";
static const char mime_portal_files[] = "application/vnd.portal.files";

struct remotter_server_files {
	FILEDESCRIPTORW *	descriptors;
	UINT32			count;
	gchar **		uris; /* the downloaded top-level entries, NULL until the first paste */
};


/* ---------- Common ---------- */

typedef struct {
	gchar *		path;
	gboolean	is_dir;
} RemotterLocalFile;

static void remotter_local_file_free(gpointer p)
{
	RemotterLocalFile *f = p;
	g_free(f->path);
	g_free(f);
}

static UINT remotter_files_contents_response(CliprdrClientContext *context, const CLIPRDR_FILE_CONTENTS_RESPONSE *response)
{
	rfClipboard *clipboard = (rfClipboard *)context->custom;

	if (!clipboard || !response)
		return CHANNEL_RC_OK;

	g_mutex_lock(&clipboard->files_mutex);
	if (clipboard->files_waiting && response->streamId == clipboard->files_stream_id) {
		gboolean ok = (response->common.msgFlags & CB_RESPONSE_OK) && !(response->common.msgFlags & CB_RESPONSE_FAIL);
		g_clear_pointer(&clipboard->files_data, g_free);
		clipboard->files_data_len = 0;
		if (ok && response->requestedData && response->cbRequested > 0) {
			clipboard->files_data = g_memdup2(response->requestedData, response->cbRequested);
			clipboard->files_data_len = response->cbRequested;
		}
		clipboard->files_success = ok;
		clipboard->files_waiting = FALSE;
		g_cond_signal(&clipboard->files_cond);
	} else {
		REMMINA_PLUGIN_DEBUG("ignoring a FileContents response for stream %u, which nobody waits for", response->streamId);
	}
	g_mutex_unlock(&clipboard->files_mutex);
	return CHANNEL_RC_OK;
}

/* The server reads a local file of the list it was given (channel thread) */
static UINT remotter_files_contents_request(CliprdrClientContext *context, const CLIPRDR_FILE_CONTENTS_REQUEST *request)
{
	rfClipboard *clipboard = (rfClipboard *)context->custom;
	CLIPRDR_FILE_CONTENTS_RESPONSE response = { 0 };
	guint64 offset = ((guint64)request->nPositionHigh << 32) | request->nPositionLow;
	gchar *path = NULL;
	gboolean is_dir = FALSE;
	BYTE *data = NULL;
	const gchar *problem = NULL;
	int err = 0;
	UINT rc;

#if FREERDP_VERSION_MAJOR >= 3
	response.common.msgType = CB_FILECONTENTS_RESPONSE;
	response.common.msgFlags = CB_RESPONSE_FAIL;
#else
	response.msgType = CB_FILECONTENTS_RESPONSE;
	response.msgFlags = CB_RESPONSE_FAIL;
#endif
	response.streamId = request->streamId;

	g_mutex_lock(&clipboard->files_mutex);
	if (clipboard->local_files && request->listIndex < clipboard->local_files->len) {
		RemotterLocalFile *f = g_ptr_array_index(clipboard->local_files, request->listIndex);
		path = g_strdup(f->path);
		is_dir = f->is_dir;
	}
	g_mutex_unlock(&clipboard->files_mutex);

	if (!path) {
		problem = "no such entry in the file list";
	} else if (is_dir) {
		problem = "it is a folder";
	} else if (request->dwFlags & FILECONTENTS_SIZE) {
		GStatBuf st;
		if (g_stat(path, &st) == 0) {
			guint64 size = GUINT64_TO_LE((guint64)st.st_size);
			data = g_memdup2(&size, sizeof(size));
			response.cbRequested = sizeof(size);
		} else {
			err = errno;
		}
	} else if (request->dwFlags & FILECONTENTS_RANGE) {
		int fd = g_open(path, O_RDONLY | O_CLOEXEC, 0);
		if (fd < 0) {
			err = errno;
		} else {
			UINT32 got = 0;
			data = g_try_malloc(MAX(request->cbRequested, 1));
			if (!data)
				problem = "out of memory";
			while (data && got < request->cbRequested) {
				ssize_t n = pread(fd, data + got, request->cbRequested - got, (off_t)(offset + got));
				if (n < 0 && errno == EINTR)
					continue;
				if (n < 0) {
					err = errno;
					break;
				}
				if (n == 0)
					break;
				got += (UINT32)n;
			}
			response.cbRequested = got;
			close(fd);
		}
	} else {
		problem = "unknown request type";
	}

	if (!problem && err == 0 && data) {
#if FREERDP_VERSION_MAJOR >= 3
		response.common.msgFlags = CB_RESPONSE_OK;
#else
		response.msgFlags = CB_RESPONSE_OK;
#endif
		response.requestedData = data;
	} else {
		response.cbRequested = 0;
		g_warning("[RDP] the remote computer asked for %s of file %u (%s) and got a failure: %s",
			  (request->dwFlags & FILECONTENTS_SIZE) ? "the size" : "a part",
			  request->listIndex, path ? path : "?", problem ? problem : g_strerror(err));
	}
	rc = context->ClientFileContentsResponse(context, &response);
	g_free(data);
	g_free(path);
	return rc;
}

void remotter_cliprdr_files_init(rfClipboard *clipboard, CliprdrClientContext *cliprdr)
{
	g_mutex_lock(&clipboard->files_mutex);
	clipboard->files_abort = FALSE;
	clipboard->files_lost = FALSE;
	clipboard->files_waiting = FALSE;
	clipboard->server_clip_flags = 0;
	g_mutex_unlock(&clipboard->files_mutex);

	/* Remotter serves and downloads files itself: FreeRDP's file context
	 * (client_cliprdr_file.h) would also mount an empty FUSE folder in /tmp
	 * for every connection, left behind when Remotter is killed */
	cliprdr->ServerFileContentsRequest = remotter_files_contents_request;
	cliprdr->ServerFileContentsResponse = remotter_files_contents_response;
}

void remotter_cliprdr_files_free(rfClipboard *clipboard)
{
	remotter_cliprdr_files_abort(clipboard);
	g_mutex_lock(&clipboard->files_mutex);
	g_clear_pointer(&clipboard->files_data, g_free);
	clipboard->files_data_len = 0;
	g_clear_pointer(&clipboard->local_files, g_ptr_array_unref);
	g_mutex_unlock(&clipboard->files_mutex);
}

void remotter_cliprdr_files_server_capabilities(rfClipboard *clipboard, const CLIPRDR_CAPABILITIES *capabilities)
{
	UINT32 flags = 0;
	const BYTE *p;
	UINT32 i;

	if (!capabilities)
		return;

	p = (const BYTE *)capabilities->capabilitySets;
	for (i = 0; p && i < capabilities->cCapabilitiesSets; i++) {
		const CLIPRDR_CAPABILITY_SET *set = (const CLIPRDR_CAPABILITY_SET *)p;
		if (set->capabilitySetType == CB_CAPSTYPE_GENERAL)
			flags = ((const CLIPRDR_GENERAL_CAPABILITY_SET *)set)->generalFlags;
		p += set->capabilitySetLength;
	}
	clipboard->server_clip_flags = flags;
	REMMINA_PLUGIN_DEBUG("server clipboard flags 0x%08X: file copy and paste %s", flags,
			     (flags & CB_STREAM_FILECLIP_ENABLED) ? "supported" : "not supported");
}

UINT32 remotter_cliprdr_files_client_flags(rfClipboard *clipboard)
{
	if (!(clipboard->server_clip_flags & CB_STREAM_FILECLIP_ENABLED))
		return 0;
	/* No file paths: the server gets only names. No clip data locking. */
	return CB_STREAM_FILECLIP_ENABLED | CB_FILECLIP_NO_FILE_PATHS | CB_HUGE_FILE_SUPPORT_ENABLED;
}

void remotter_cliprdr_files_abort(rfClipboard *clipboard)
{
	g_mutex_lock(&clipboard->files_mutex);
	clipboard->files_abort = TRUE;
	g_cond_signal(&clipboard->files_cond);
	g_mutex_unlock(&clipboard->files_mutex);
}

void remotter_cliprdr_files_connection_lost(rfClipboard *clipboard)
{
	g_mutex_lock(&clipboard->files_mutex);
	clipboard->files_abort = TRUE;
	clipboard->files_lost = TRUE;
	g_cond_signal(&clipboard->files_cond);
	g_mutex_unlock(&clipboard->files_mutex);
}

static void remotter_files_show_error(RemminaProtocolWidget *gp, const gchar *headline, const gchar *details)
{
	GtkWidget *top = gp ? gtk_widget_get_toplevel(GTK_WIDGET(gp)) : NULL;
	GtkWindow *parent = (top && GTK_IS_WINDOW(top)) ? GTK_WINDOW(top) : NULL;
	GtkWidget *dialog;
	static gchar *last_text;
	static gint64 last_time;
	gchar *text = g_strconcat(headline, "\n", details, NULL);
	gint64 now = g_get_monotonic_time();

	g_warning("[RDP] %s %s", headline, details);
	/* An application may ask for the files in two formats in a row: one
	 * dialog for the same failure is enough */
	if (g_strcmp0(text, last_text) == 0 && now - last_time < 3 * G_USEC_PER_SEC) {
		g_free(text);
		return;
	}
	g_free(last_text);
	last_text = text;
	last_time = now;

	dialog = gtk_message_dialog_new(parent, GTK_DIALOG_DESTROY_WITH_PARENT, GTK_MESSAGE_ERROR,
					GTK_BUTTONS_CLOSE, "%s", headline);
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", details);
	gtk_window_set_title(GTK_WINDOW(dialog), _("Copying files"));
	/* Readable width, and text customer service can select and copy */
	GList *labels = gtk_container_get_children(GTK_CONTAINER(gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(dialog))));
	for (GList *l = labels; l; l = l->next) {
		if (GTK_IS_LABEL(l->data)) {
			gtk_label_set_selectable(GTK_LABEL(l->data), TRUE);
			gtk_label_set_width_chars(GTK_LABEL(l->data), 50);
			gtk_label_set_max_width_chars(GTK_LABEL(l->data), 70);
		}
	}
	g_list_free(labels);
	g_signal_connect(dialog, "response", G_CALLBACK(gtk_widget_destroy), NULL);
	gtk_widget_show(dialog);
}


/* ---------- This computer -> remote ---------- */

UINT32 remotter_cliprdr_files_local_format_id(rfClipboard *clipboard)
{
	return remotter_cliprdr_files_client_flags(clipboard) ? REMOTTER_CLIPRDR_LOCAL_FILE_FORMAT_ID : 0;
}

static gboolean remotter_files_uris_have_files(gchar **uris)
{
	for (gchar **u = uris; u && *u; u++)
		if (g_str_has_prefix(*u, "file:"))
			return TRUE;
	return FALSE;
}

/* Every local file of the list exists here */
static gboolean remotter_files_uris_readable(gchar **uris)
{
	gboolean any = FALSE;

	for (gchar **u = uris; u && *u; u++) {
		gchar *path;
		gboolean ok;
		if (!g_str_has_prefix(*u, "file:"))
			continue;
		path = g_filename_from_uri(*u, NULL, NULL);
		ok = path && g_file_test(path, G_FILE_TEST_EXISTS);
		g_free(path);
		if (!ok)
			return FALSE;
		any = TRUE;
	}
	return any;
}

gboolean remotter_cliprdr_files_local_has_files(rfClipboard *clipboard, GtkClipboard *gtkClipboard, GdkAtom *targets, gint count)
{
	gboolean uri_list = FALSE;
	gboolean files = FALSE;
	gchar **uris;

	if (remotter_cliprdr_files_local_format_id(clipboard) == 0)
		return FALSE;

	for (gint i = 0; i < count; i++) {
		gchar *name = gdk_atom_name(targets[i]);
		if (g_strcmp0(name, mime_gnome_copied_files) == 0 || g_strcmp0(name, mime_portal_filetransfer) == 0 ||
		    g_strcmp0(name, mime_portal_files) == 0)
			files = TRUE;
		else if (g_strcmp0(name, mime_uri_list) == 0)
			uri_list = TRUE;
		g_free(name);
	}
	if (files || !uri_list)
		return files;

	/* text/uri-list alone may be a web link: offer files only for file: URIs */
	uris = gtk_clipboard_wait_for_uris(gtkClipboard);
	files = remotter_files_uris_have_files(uris);
	g_strfreev(uris);
	return files;
}

static gchar **remotter_files_wait_for_uris(GtkClipboard *gtkClipboard, const char *mime)
{
	GtkSelectionData *data = gtk_clipboard_wait_for_contents(gtkClipboard, gdk_atom_intern(mime, FALSE));
	gchar **uris = NULL;

	if (!data)
		return NULL;
	/* GTK fetches the files from the file transfer portal and returns
	 * paths the sandbox can read */
	uris = gtk_selection_data_get_uris(data);
	gtk_selection_data_free(data);
	return uris;
}

static gchar **remotter_files_local_uris(GtkClipboard *gtkClipboard)
{
	static const char *const fallbacks[] = { mime_portal_filetransfer, mime_portal_files };
	gchar **uris = gtk_clipboard_wait_for_uris(gtkClipboard);

	if (remotter_files_uris_readable(uris))
		return uris;

	/* In the Flatpak, text/uri-list holds the host's paths, which the
	 * sandbox does not see: the file transfer portal gives readable ones */
	for (gsize i = 0; i < G_N_ELEMENTS(fallbacks); i++) {
		gchar **other = remotter_files_wait_for_uris(gtkClipboard, fallbacks[i]);
		if (remotter_files_uris_readable(other)) {
			REMMINA_PLUGIN_DEBUG("local files read through %s", fallbacks[i]);
			g_strfreev(uris);
			return other;
		}
		if (!uris && other)
			uris = other;
		else
			g_strfreev(other);
	}
	return uris;
}

/* Characters Windows does not allow in a file name */
static gboolean remotter_files_name_ok_on_windows(const gchar *name)
{
	for (const gchar *c = name; *c; c++)
		if ((guchar)*c < 0x20 || strchr("\\/:*?\"<>|", *c))
			return FALSE;
	return TRUE;
}

/* Adds path (shown on the server as remote) and, for a folder, everything in
 * it, in the order of the list sent to the server */
static gboolean remotter_files_add_local(GArray *descriptors, GPtrArray *files, const gchar *path,
					 const gchar *remote, gint depth, GError **error)
{
	FILEDESCRIPTORW d = { 0 };
	RemotterLocalFile *f;
	GStatBuf st;
	gunichar2 *wname;
	glong wlen = 0;
	guint64 ft;
	gboolean is_dir;

	if (depth > 32) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, _("%s is more than 32 folders deep."), path);
		return FALSE;
	}
	if (g_stat(path, &st) != 0) {
		int e = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e), _("Cannot read %s: %s."), path, g_strerror(e));
		return FALSE;
	}
	is_dir = S_ISDIR(st.st_mode);
	if (!is_dir && !S_ISREG(st.st_mode)) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE,
			    _("%s is not a file or a folder (a device, socket or pipe cannot be copied)."), path);
		return FALSE;
	}

	wname = g_utf8_to_utf16(remote, -1, NULL, &wlen, NULL);
	if (!wname || wlen >= (glong)G_N_ELEMENTS(d.cFileName)) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FILENAME_TOO_LONG,
			    _("The name %s is longer than a Windows file list allows (259 characters, folders included)."), remote);
		g_free(wname);
		return FALSE;
	}
	memcpy(d.cFileName, wname, wlen * sizeof(gunichar2));
	g_free(wname);
	d.dwFlags = FD_ATTRIBUTES | FD_FILESIZE | FD_WRITESTIME | FD_PROGRESSUI;
	d.dwFileAttributes = is_dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
	if (!is_dir) {
		d.nFileSizeHigh = (DWORD)((guint64)st.st_size >> 32);
		d.nFileSizeLow = (DWORD)((guint64)st.st_size & 0xFFFFFFFF);
	}
	ft = ((guint64)st.st_mtime + FILETIME_TO_UNIX_EPOCH) * 10000000ULL + (guint64)st.st_mtim.tv_nsec / 100;
	d.ftLastWriteTime.dwHighDateTime = (DWORD)(ft >> 32);
	d.ftLastWriteTime.dwLowDateTime = (DWORD)(ft & 0xFFFFFFFF);
	g_array_append_val(descriptors, d);

	f = g_new0(RemotterLocalFile, 1);
	f->path = g_strdup(path);
	f->is_dir = is_dir;
	g_ptr_array_add(files, f);

	if (is_dir) {
		GError *derr = NULL;
		GDir *dir = g_dir_open(path, 0, &derr);
		const gchar *child;
		gboolean ok = TRUE;
		if (!dir) {
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED, _("Cannot read the folder %s: %s."), path, derr->message);
			g_error_free(derr);
			return FALSE;
		}
		while (ok && (child = g_dir_read_name(dir))) {
			gchar *child_path = g_build_filename(path, child, NULL);
			gchar *child_name = g_filename_to_utf8(child, -1, NULL, NULL, NULL);
			if (!child_name || !remotter_files_name_ok_on_windows(child_name)) {
				g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME,
					    _("Windows does not allow the name of %s (no \\ / : * ? \" < > | in names)."), child_path);
				ok = FALSE;
			} else {
				gchar *child_remote = g_strconcat(remote, "\\", child_name, NULL);
				ok = remotter_files_add_local(descriptors, files, child_path, child_remote, depth + 1, error);
				g_free(child_remote);
			}
			g_free(child_name);
			g_free(child_path);
		}
		g_dir_close(dir);
		return ok;
	}
	return TRUE;
}

BYTE *remotter_cliprdr_files_local_file_list(rfClipboard *clipboard, GtkClipboard *gtkClipboard, size_t *size)
{
	gchar **uris;
	GArray *descriptors = g_array_new(FALSE, TRUE, sizeof(FILEDESCRIPTORW));
	GPtrArray *files = g_ptr_array_new_with_free_func(remotter_local_file_free);
	GError *error = NULL;
	BYTE *out = NULL;
	UINT32 outsize = 0;
	gboolean any = FALSE;

	*size = 0;
	if (!gtkClipboard)
		goto done;

	uris = remotter_files_local_uris(gtkClipboard);
	for (gchar **u = uris; !error && u && *u; u++) {
		gchar *path, *base, *name;
		if (!g_str_has_prefix(*u, "file:"))
			continue;
		any = TRUE;
		path = g_filename_from_uri(*u, NULL, NULL);
		if (!path) {
			g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, _("%s is not a local file."), *u);
			break;
		}
		base = g_path_get_basename(path);
		name = g_filename_to_utf8(base, -1, NULL, NULL, NULL);
		if (!name || !remotter_files_name_ok_on_windows(name))
			g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME,
				    _("Windows does not allow the name of %s (no \\ / : * ? \" < > | in names)."), path);
		else
			(void)remotter_files_add_local(descriptors, files, path, name, 0, &error);
		g_free(name);
		g_free(base);
		g_free(path);
	}
	g_strfreev(uris);

	if (!error && !any)
		g_set_error(&error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
			    _("The clipboard has no files that Remotter can read. Copy the files again."));
	if (!error) {
		UINT rc = cliprdr_serialize_file_list_ex(clipboard->server_clip_flags, (FILEDESCRIPTORW *)descriptors->data,
							 descriptors->len, &out, &outsize);
		if (rc == ERROR_FILE_TOO_LARGE)
			g_set_error(&error, G_IO_ERROR, G_IO_ERROR_FAILED,
				    _("A file is 2 GB or larger, and the remote computer does not accept files that big over the clipboard."));
		else if (rc != CHANNEL_RC_OK)
			g_set_error(&error, G_IO_ERROR, G_IO_ERROR_FAILED, _("FreeRDP could not make the file list (error 0x%08X)."), rc);
	}

	if (!error) {
		REMMINA_PLUGIN_DEBUG("sending the server a list of %u local files and folders", descriptors->len);
		/* What the server's FileContents requests refer to, by index */
		g_mutex_lock(&clipboard->files_mutex);
		g_clear_pointer(&clipboard->local_files, g_ptr_array_unref);
		clipboard->local_files = g_ptr_array_ref(files);
		g_mutex_unlock(&clipboard->files_mutex);
		*size = outsize;
	} else {
		free(out);
		out = NULL;
		if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND) && gtk_clipboard_get_owner(gtkClipboard) != NULL)
			/* The files were copied in another Remotter connection,
			 * which has already said why it could not get them */
			g_warning("[RDP] The copied files could not be given to the remote computer: %s", error->message);
		else
			remotter_files_show_error(clipboard->rfi ? clipboard->rfi->protocol_widget : NULL,
						  _("The copied files could not be given to the remote computer."), error->message);
		g_error_free(error);
	}
done:
	g_array_free(descriptors, TRUE);
	g_ptr_array_unref(files);
	return out;
}


/* ---------- Remote -> this computer ---------- */

gboolean remotter_cliprdr_files_is_server_format(const CLIPRDR_FORMAT *format)
{
	return format->formatName && strcmp(format->formatName, REMOTTER_CLIPRDR_FILE_FORMAT_NAME) == 0;
}

void remotter_cliprdr_files_add_targets(GtkTargetList *list, UINT32 server_format_id)
{
	gtk_target_list_add(list, gdk_atom_intern(mime_gnome_copied_files, FALSE), 0, server_format_id);
	gtk_target_list_add(list, gdk_atom_intern(mime_uri_list, FALSE), 0, server_format_id);
}

RemotterServerFiles *remotter_cliprdr_files_server_list_new(const BYTE *data, size_t size)
{
	FILEDESCRIPTORW *descriptors = NULL;
	UINT32 count = 0;
	RemotterServerFiles *files;
	UINT rc;

	if (!data || size == 0 || size > UINT32_MAX)
		return NULL;
	rc = cliprdr_parse_file_list(data, (UINT32)size, &descriptors, &count);
	if (rc != CHANNEL_RC_OK || count == 0) {
		g_warning("[RDP] the file list from the server cannot be read (error 0x%08X, %u files)", rc, count);
		free(descriptors);
		return NULL;
	}
	files = g_new0(RemotterServerFiles, 1);
	files->descriptors = descriptors;
	files->count = count;
	REMMINA_PLUGIN_DEBUG("the server copied %u files and folders", count);
	return files;
}

void remotter_cliprdr_files_server_list_free(RemotterServerFiles *files)
{
	if (!files)
		return;
	free(files->descriptors);
	g_strfreev(files->uris);
	g_free(files);
}

static void remotter_files_remove_tree(const gchar *path)
{
	GStatBuf st;

	if (g_lstat(path, &st) != 0)
		return;
	if (S_ISDIR(st.st_mode)) {
		GDir *dir = g_dir_open(path, 0, NULL);
		const gchar *name;
		while (dir && (name = g_dir_read_name(dir))) {
			gchar *child = g_build_filename(path, name, NULL);
			remotter_files_remove_tree(child);
			g_free(child);
		}
		if (dir)
			g_dir_close(dir);
		(void)g_rmdir(path);
	} else {
		(void)g_remove(path);
	}
}

static gchar *remotter_files_make_download_dir(GError **error)
{
	gchar *base = g_build_filename(g_get_user_cache_dir(), REMOTTER_DIR_NAME, "clipboard", NULL);
	GDir *dir;
	const gchar *name;
	gint64 now = g_get_real_time() / G_USEC_PER_SEC;
	GDateTime *dt;
	gchar *stamp, *path;

	if (g_mkdir_with_parents(base, 0700) != 0) {
		int e = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
			    _("Cannot create the folder %s: %s."), base, g_strerror(e));
		g_free(base);
		return NULL;
	}

	/* Remove what earlier pastes left, once applications are done copying it */
	dir = g_dir_open(base, 0, NULL);
	while (dir && (name = g_dir_read_name(dir))) {
		gchar *old = g_build_filename(base, name, NULL);
		GStatBuf st;
		if (g_lstat(old, &st) == 0 && now - (gint64)st.st_mtime > FILES_KEEP_SECONDS)
			remotter_files_remove_tree(old);
		g_free(old);
	}
	if (dir)
		g_dir_close(dir);

	dt = g_date_time_new_now_local();
	stamp = g_date_time_format(dt, "%Y%m%d-%H%M%S");
	g_date_time_unref(dt);
	path = g_strdup_printf("%s/%s-XXXXXX", base, stamp);
	g_free(stamp);
	if (!g_mkdtemp_full(path, 0700)) {
		int e = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
			    _("Cannot create a folder in %s: %s."), base, g_strerror(e));
		g_free(path);
		path = NULL;
	}
	g_free(base);
	return path;
}

/* The descriptor's name as a relative path with '/', or NULL if it is not
 * safe to use (absolute, empty parts, "." or "..") */
static gchar *remotter_files_descriptor_path(const FILEDESCRIPTORW *descriptor, GError **error)
{
	glong len = 0;
	gchar *name;
	gchar **parts;
	gboolean ok = TRUE;

	while (len < (glong)G_N_ELEMENTS(descriptor->cFileName) && descriptor->cFileName[len])
		len++;
	name = g_utf16_to_utf8((const gunichar2 *)descriptor->cFileName, len, NULL, NULL, NULL);
	if (!name || !*name) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME,
			    _("The remote computer sent a file name that is empty or not valid text."));
		g_free(name);
		return NULL;
	}
	g_strdelimit(name, "\\", '/');
	parts = g_strsplit(name, "/", -1);
	for (gchar **p = parts; *p; p++)
		if (!**p || strcmp(*p, ".") == 0 || strcmp(*p, "..") == 0)
			ok = FALSE;
	g_strfreev(parts);
	if (!ok) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME,
			    _("The remote computer sent an unsafe file name, which was refused: %s"), name);
		g_free(name);
		return NULL;
	}
	return name;
}

static gboolean remotter_files_cancelled(rfClipboard *clipboard, gint generation)
{
	/* files_mutex is held */
	return clipboard->files_abort || g_atomic_int_get(&clipboard->srv_data_generation) != generation;
}

/* One FileContents request, waiting for the answer while GTK keeps running */
static gboolean remotter_files_request(rfClipboard *clipboard, gint generation, UINT32 index, UINT32 flags,
				       guint64 offset, UINT32 size, BYTE **data, UINT32 *len, const gchar *name,
				       GError **error)
{
	CLIPRDR_FILE_CONTENTS_REQUEST request = { 0 };
	gint64 deadline;
	gboolean cancelled = FALSE, timeout = FALSE, success = FALSE, lost = FALSE;
	UINT rc = ERROR_INTERNAL_ERROR;

	*data = NULL;
	*len = 0;
#if FREERDP_VERSION_MAJOR >= 3
	request.common.msgType = CB_FILECONTENTS_REQUEST;
#else
	request.msgType = CB_FILECONTENTS_REQUEST;
#endif
	request.listIndex = index;
	request.dwFlags = flags;
	request.nPositionLow = (UINT32)(offset & 0xFFFFFFFF);
	request.nPositionHigh = (UINT32)(offset >> 32);
	request.cbRequested = size;

	g_mutex_lock(&clipboard->files_mutex);
	if (remotter_files_cancelled(clipboard, generation)) {
		lost = clipboard->files_lost;
		g_mutex_unlock(&clipboard->files_mutex);
		if (lost)
			g_set_error(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_CLOSED,
				    _("The connection to the remote computer was lost while downloading %s."), name);
		else
			g_set_error(error, G_IO_ERROR, G_IO_ERROR_CANCELLED, _("The download was stopped."));
		return FALSE;
	}
	request.streamId = ++clipboard->files_stream_id;
	clipboard->files_waiting = TRUE;
	clipboard->files_success = FALSE;
	g_clear_pointer(&clipboard->files_data, g_free);
	clipboard->files_data_len = 0;
	g_mutex_unlock(&clipboard->files_mutex);

	if (clipboard->context && clipboard->context->ClientFileContentsRequest)
		rc = clipboard->context->ClientFileContentsRequest(clipboard->context, &request);
	if (rc != CHANNEL_RC_OK) {
		g_mutex_lock(&clipboard->files_mutex);
		clipboard->files_waiting = FALSE;
		g_mutex_unlock(&clipboard->files_mutex);
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
			    _("Cannot ask the remote computer for %s: the clipboard channel returned error 0x%08X."), name, rc);
		return FALSE;
	}

	deadline = g_get_monotonic_time() + FILES_REPLY_TIMEOUT_SECONDS * G_USEC_PER_SEC;
	g_mutex_lock(&clipboard->files_mutex);
	while (clipboard->files_waiting) {
		gint64 now = g_get_monotonic_time();
		if (remotter_files_cancelled(clipboard, generation)) {
			cancelled = TRUE;
			break;
		}
		if (now >= deadline) {
			timeout = TRUE;
			break;
		}
		g_cond_wait_until(&clipboard->files_cond, &clipboard->files_mutex, now + 5 * G_TIME_SPAN_MILLISECOND);
		if (!clipboard->files_waiting)
			break;
		/* Keep the window responsive, as rdp_cliprdr.c does for text */
		g_mutex_unlock(&clipboard->files_mutex);
		gtk_main_iteration_do(FALSE);
		g_mutex_lock(&clipboard->files_mutex);
	}
	clipboard->files_waiting = FALSE; /* a late answer is ignored */
	lost = cancelled && clipboard->files_lost;
	if (!cancelled && !timeout && clipboard->files_success) {
		success = TRUE;
		*data = clipboard->files_data;
		*len = clipboard->files_data_len;
		clipboard->files_data = NULL;
		clipboard->files_data_len = 0;
	}
	g_mutex_unlock(&clipboard->files_mutex);

	if (lost)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_CLOSED,
			    _("The connection to the remote computer was lost while downloading %s."), name);
	else if (cancelled)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_CANCELLED, _("The download was stopped."));
	else if (timeout)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT,
			    _("The remote computer did not send %s within %d seconds."), name, FILES_REPLY_TIMEOUT_SECONDS);
	else if (!success)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
			    _("The remote computer refused to send %s (its FileContents answer was a failure). "
			      "The file may be open in another program, or the copy on the remote computer was replaced."), name);
	return success;
}

static void remotter_files_set_mtime(const FILEDESCRIPTORW *descriptor, const gchar *path)
{
	guint64 filetime, seconds;
	struct timeval times[2];

	if (!(descriptor->dwFlags & FD_WRITESTIME))
		return;
	filetime = ((guint64)descriptor->ftLastWriteTime.dwHighDateTime << 32) | descriptor->ftLastWriteTime.dwLowDateTime;
	seconds = filetime / 10000000ULL;
	seconds = seconds > FILETIME_TO_UNIX_EPOCH ? seconds - FILETIME_TO_UNIX_EPOCH : 0;
	times[0].tv_sec = times[1].tv_sec = (time_t)seconds;
	times[0].tv_usec = times[1].tv_usec = (suseconds_t)((filetime % 10000000ULL) / 10);
	(void)utimes(path, times);
}

static gboolean remotter_files_download_file(rfClipboard *clipboard, gint generation, UINT32 index,
					     const FILEDESCRIPTORW *descriptor, const gchar *path,
					     const gchar *name, GError **error)
{
	guint64 size = 0, offset = 0;
	gboolean ok = TRUE;
	FILE *fp;

	if (descriptor->dwFlags & FD_FILESIZE) {
		size = ((guint64)descriptor->nFileSizeHigh << 32) | descriptor->nFileSizeLow;
	} else {
		BYTE *data;
		UINT32 len;
		if (!remotter_files_request(clipboard, generation, index, FILECONTENTS_SIZE, 0, sizeof(guint64),
					    &data, &len, name, error))
			return FALSE;
		if (len < sizeof(guint64)) {
			g_free(data);
			g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
				    _("The remote computer did not say how big %s is."), name);
			return FALSE;
		}
		memcpy(&size, data, sizeof(size));
		size = GUINT64_FROM_LE(size);
		g_free(data);
	}

	fp = g_fopen(path, "wb");
	if (!fp) {
		int e = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
			    _("Cannot create %s: %s."), path, g_strerror(e));
		return FALSE;
	}

	while (ok && offset < size) {
		UINT32 requested = (UINT32)MIN((guint64)FILES_CHUNK, size - offset);
		BYTE *data;
		UINT32 len;
		if (!remotter_files_request(clipboard, generation, index, FILECONTENTS_RANGE, offset, requested,
					    &data, &len, name, error)) {
			ok = FALSE;
		} else if (len == 0 || len > requested) {
			g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
				    _("The remote computer sent %u bytes of %s at byte %" G_GUINT64_FORMAT
				      " instead of up to %u."), len, name, offset, requested);
			ok = FALSE;
		} else if (fwrite(data, 1, len, fp) != len) {
			int e = errno;
			g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
				    _("Cannot write %s: %s."), path, g_strerror(e));
			ok = FALSE;
		} else {
			offset += len;
		}
		g_free(data);
	}

	if (fclose(fp) != 0 && ok) {
		int e = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
			    _("Cannot write %s: %s."), path, g_strerror(e));
		ok = FALSE;
	}
	if (!ok)
		(void)g_remove(path);
	else
		remotter_files_set_mtime(descriptor, path);
	return ok;
}

/* Downloads every file of the list. Returns the URIs of the top-level
 * entries, or NULL with error set. */
static gchar **remotter_files_download(rfClipboard *clipboard, gint generation, const FILEDESCRIPTORW *descriptors,
				       UINT32 count, GError **error)
{
	gchar *dir = remotter_files_make_download_dir(error);
	GPtrArray *uris;
	GHashTable *top;
	gboolean ok = TRUE;
	guint64 total = 0;
	gint64 start = g_get_monotonic_time();

	if (!dir)
		return NULL;

	uris = g_ptr_array_new_with_free_func(g_free);
	top = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

	for (UINT32 i = 0; ok && i < count; i++) {
		const FILEDESCRIPTORW *d = &descriptors[i];
		gchar *rel = remotter_files_descriptor_path(d, error);
		gchar *path, *slash, *first;
		gboolean is_dir;

		if (!rel) {
			ok = FALSE;
			break;
		}
		path = g_build_filename(dir, rel, NULL);
		is_dir = (d->dwFlags & FD_ATTRIBUTES) && (d->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);

		if (is_dir) {
			if (g_mkdir_with_parents(path, 0755) != 0) {
				int e = errno;
				g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
					    _("Cannot create the folder %s: %s."), path, g_strerror(e));
				ok = FALSE;
			}
		} else {
			gchar *parent = g_path_get_dirname(path);
			if (g_mkdir_with_parents(parent, 0755) != 0) {
				int e = errno;
				g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(e),
					    _("Cannot create the folder %s: %s."), parent, g_strerror(e));
				ok = FALSE;
			} else {
				ok = remotter_files_download_file(clipboard, generation, i, d, path, rel, error);
				if (ok && (d->dwFlags & FD_FILESIZE))
					total += ((guint64)d->nFileSizeHigh << 32) | d->nFileSizeLow;
			}
			g_free(parent);
		}

		/* What the local application pastes: the top-level entries */
		slash = strchr(rel, '/');
		first = slash ? g_strndup(rel, slash - rel) : g_strdup(rel);
		if (ok && !g_hash_table_contains(top, first)) {
			gchar *top_path = g_build_filename(dir, first, NULL);
			g_ptr_array_add(uris, g_filename_to_uri(top_path, NULL, NULL));
			g_free(top_path);
			g_hash_table_add(top, first);
		} else {
			g_free(first);
		}
		g_free(path);
		g_free(rel);
	}
	g_hash_table_destroy(top);

	if (!ok) {
		remotter_files_remove_tree(dir);
		g_free(dir);
		g_ptr_array_free(uris, TRUE);
		return NULL;
	}
	REMMINA_PLUGIN_DEBUG("downloaded %u entries (%" G_GUINT64_FORMAT " bytes) into %s in %" G_GINT64_FORMAT " ms",
			     count, total, dir, (g_get_monotonic_time() - start) / 1000);
	g_free(dir);
	g_ptr_array_add(uris, NULL);
	return (gchar **)g_ptr_array_free(uris, FALSE);
}

void remotter_cliprdr_files_paste(RemminaProtocolWidget *gp, rfClipboard *clipboard, GtkSelectionData *selection_data)
{
	RemotterServerFiles *files = NULL;
	FILEDESCRIPTORW *descriptors = NULL;
	UINT32 count = 0;
	gchar **uris = NULL;
	gint generation = 0;
	gchar *target;

	pthread_mutex_lock(&clipboard->srv_data_mutex);
	if (clipboard->server_file_format_id != 0 && clipboard->format == clipboard->server_file_format_id)
		files = clipboard->srv_data;
	if (files) {
		if (files->uris)
			uris = g_strdupv(files->uris);
		else
			descriptors = g_memdup2(files->descriptors, sizeof(FILEDESCRIPTORW) * files->count);
		count = files->count;
		generation = g_atomic_int_get(&clipboard->srv_data_generation);
	}
	pthread_mutex_unlock(&clipboard->srv_data_mutex);

	if (!files) {
		remotter_files_show_error(gp, _("The files copied on the remote computer could not be pasted."),
					  _("The remote computer did not send the list of copied files: its answer was a "
					    "failure, empty or not readable, or it did not come within a few seconds.\n\n"
					    "Nothing was pasted. Copy the files again on the remote computer and paste again."));
		return;
	}

	if (!uris) {
		GError *error = NULL;

		if (clipboard->files_downloading) {
			g_message("[RDP] files from the remote computer are already being downloaded; paste again when it is done");
			g_free(descriptors);
			return;
		}
		/* complete_cleanup_on_main_thread() waits while this is set */
		clipboard->files_downloading = TRUE;
		uris = remotter_files_download(clipboard, generation, descriptors, count, &error);
		clipboard->files_downloading = FALSE;
		g_free(descriptors);

		if (!uris) {
			if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
				gchar *details = g_strdup_printf(_("%s\n\nNothing was pasted. Copy the files again on the "
								   "remote computer and paste again."),
								 error ? error->message : _("Unknown error."));
				remotter_files_show_error(gp, _("The files copied on the remote computer could not be pasted."), details);
				g_free(details);
			} else {
				REMMINA_PLUGIN_DEBUG("gp=%p the download of remote files was stopped", gp);
			}
			g_clear_error(&error);
			return;
		}

		pthread_mutex_lock(&clipboard->srv_data_mutex);
		if (clipboard->srv_data == files && g_atomic_int_get(&clipboard->srv_data_generation) == generation && !files->uris)
			files->uris = g_strdupv(uris);
		pthread_mutex_unlock(&clipboard->srv_data_mutex);
	}

	target = gdk_atom_name(gtk_selection_data_get_target(selection_data));
	if (g_strcmp0(target, mime_gnome_copied_files) == 0) {
		gchar *joined = g_strjoinv("\n", uris);
		gchar *text = g_strconcat("copy\n", joined, NULL);
		gtk_selection_data_set(selection_data, gtk_selection_data_get_target(selection_data), 8,
				       (const guchar *)text, (gint)strlen(text));
		g_free(text);
		g_free(joined);
	} else {
		gtk_selection_data_set_uris(selection_data, uris);
	}
	REMMINA_PLUGIN_DEBUG("gp=%p pasting %u remote files as %s", gp, g_strv_length(uris), target);
	g_free(target);
	g_strfreev(uris);
}
