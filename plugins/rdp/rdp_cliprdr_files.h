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

/* Remotter: copy and paste of files over the RDP clipboard, both ways.
 *
 * This computer -> remote: the files on the local clipboard are announced to
 * the server as FileGroupDescriptorW; the server's FileContents requests
 * are answered from the list made when it asked for that format.
 *
 * Remote -> this computer: when a local application pastes, the files are
 * downloaded with FileContents requests into
 * ~/.cache/remotter/clipboard/<time>-XXXXXX/ and offered as
 * x-special/gnome-copied-files and text/uri-list.
 *
 * FreeRDP's own file context (client_cliprdr_file.h) is not used: with FUSE
 * it mounts a folder in /tmp for every connection, and the Flatpak has no
 * FUSE. */

#pragma once

#include "rdp_plugin.h"

#define REMOTTER_CLIPRDR_FILE_FORMAT_NAME "FileGroupDescriptorW"
/* The id Remotter gives its FileGroupDescriptorW; the server goes by the name */
#define REMOTTER_CLIPRDR_LOCAL_FILE_FORMAT_ID 0xC0F0

/* The file list the server announced (remote -> this computer). It is
 * clipboard->srv_data while clipboard->format is the server's file format. */
typedef struct remotter_server_files RemotterServerFiles;

void remotter_cliprdr_files_init(rfClipboard *clipboard, CliprdrClientContext *cliprdr);
void remotter_cliprdr_files_free(rfClipboard *clipboard);

void remotter_cliprdr_files_server_capabilities(rfClipboard *clipboard, const CLIPRDR_CAPABILITIES *capabilities);
UINT32 remotter_cliprdr_files_client_flags(rfClipboard *clipboard);
void remotter_cliprdr_files_abort(rfClipboard *clipboard);
void remotter_cliprdr_files_connection_lost(rfClipboard *clipboard);

/* This computer -> remote */
UINT32 remotter_cliprdr_files_local_format_id(rfClipboard *clipboard);
gboolean remotter_cliprdr_files_local_has_files(rfClipboard *clipboard, GtkClipboard *gtkClipboard, GdkAtom *targets, gint count);
BYTE *remotter_cliprdr_files_local_file_list(rfClipboard *clipboard, GtkClipboard *gtkClipboard, size_t *size);

/* Remote -> this computer */
gboolean remotter_cliprdr_files_is_server_format(const CLIPRDR_FORMAT *format);
void remotter_cliprdr_files_add_targets(GtkTargetList *list, UINT32 server_format_id);
RemotterServerFiles *remotter_cliprdr_files_server_list_new(const BYTE *data, size_t size);
void remotter_cliprdr_files_server_list_free(RemotterServerFiles *files);
void remotter_cliprdr_files_paste(RemminaProtocolWidget *gp, rfClipboard *clipboard, GtkSelectionData *selection_data);
