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
 * Dark or light, as the desktop says.
 *
 * GTK 3 does not follow the desktop's colour scheme by itself: on the host
 * it gets a dark theme by name (Yaru-dark), but inside the Flatpak that
 * theme is missing and GTK falls back to light Adwaita. Remotter reads the
 * colour scheme from the settings portal (org.freedesktop.appearance
 * color-scheme), which works inside and outside the sandbox, follows its
 * changes, and asks GTK for the dark variant when the desktop prefers dark
 * or when Preferences' dark theme switch is on.
 */

#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* Read the colour scheme, watch it, and apply it. Call once, after GTK is
 * initialised. */
void remotter_theme_init(void);

/* TRUE when Remotter should be dark: the desktop prefers dark, or the
 * dark theme preference is on. */
gboolean remotter_theme_prefer_dark(void);

/* Apply remotter_theme_prefer_dark() to GTK, after a preference change. */
void remotter_theme_apply(void);

G_END_DECLS
