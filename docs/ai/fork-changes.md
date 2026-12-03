# Remotter's changes to Remmina 1.4.41

Every place the fork differs from upstream, so an upstream merge knows what to
keep. Search for `Remotter:` in the code to find each one.

## 1. RDP: TLS security level 0 by default

- `plugins/rdp/rdp_plugin.h`: `REMOTTER_DEFAULT_TLS_SECLEVEL 0`.
- `plugins/rdp/rdp_plugin.c`, in `remmina_rdp_main()`: an empty or missing
  `tls-seclevel` in the profile now sets `FreeRDP_TlsSecLevel` to that value
  (upstream left FreeRDP's default, 1). The *Default* entry of the
  `tls_seclevel` list reads "Default (0 — Windows 7 compatible)".

OpenSSL level 0 allows TLS 1.0 and the old ciphers Windows 7 / 2008 R2 offer.
A profile that picks a level explicitly keeps it.

## 2. Full connection error reports

The owner's main requirement: customer service must see everything about a
failure.

- `plugins/rdp/rdp_errors.c` / `.h` (new):
  - `remotter_rdp_log_capture_install()`, called from `remmina_plugin_entry()`,
    switches FreeRDP's root WLog to a callback appender that still prints to
    stderr and keeps the last 400 lines in memory. Skipped when `WLOG_APPENDER`
    is set.
  - `remotter_rdp_log_mark()`: `remmina_rdp_main()` stores it in
    `rfi->remotter_log_mark`, so a report shows only this attempt's lines.
  - `remotter_rdp_error_details()`: server and port, user, gateway, security
    layers, requested and selected protocols, TLS level, colour depth, size,
    FreeRDP version; the FreeRDP error code with name, text and category; the
    server's error info; hints for the common errors; the FreeRDP log.
  - `remotter_rdp_errinfo_is_benign()`: logoff and user disconnects are not
    errors.
- `plugins/rdp/rdp_plugin.c`:
  - In the `freerdp_connect()` failure switch, `RT_SET_CONNECT_ERROR()` keeps
    the one-line message; after the switch it is set as
    `"<message>\n\n<details>"`.
  - After `remmina_rdp_main_loop()`: a session that ended without the user
    closing it (`rfi->remotter_local_abort`), for a reason that is not benign,
    gets "The RDP session with … ended unexpectedly: <reason>" plus details.
  - `rf_context` (in `rdp_plugin.h`) gained `remotter_log_mark` and
    `remotter_local_abort`; the main loop and `remmina_rdp_close_connection()`
    set the latter.
- `src/remotter_error_report.c` / `.h` (new): the core side, for every
  protocol. `remotter_error_report_build()` adds time, profile and its file,
  protocol, server, user, SSH tunnel, resolution and this computer (OS,
  kernel, GTK, Wayland/X11, Flatpak) to the plugin's message. Reports are
  appended to `~/.local/share/remotter/connection-errors.log` and to the debug
  window. `remotter_error_dialog_run()` is the dialog form.
- `src/remmina_message_panel.c`: `remmina_message_panel_setup_error()`, a panel
  with an error icon, the headline in bold, the report in a selectable
  monospace view under a "Technical details" expander (closed at first),
  *Copy report* and *Close*.
- `src/rcw.c`: the error panel after a disconnect with an error, and the
  dialog when the protocol widget fails during setup, use the above.

- `FREERDP_ERROR_CONNECT_CANCELLED` (the NLA login prompt was cancelled) gets
  its own headline and hints instead of "Cannot connect".
- `src/remmina_pref_dialog.c`: `remmina_prefdiag_on_grab_color_activated` and
  `remmina_prefdiag_on_use_password_activated` are no longer `static`, so
  GtkBuilder connects them (an upstream bug: their switches did nothing).

The message convention: a plugin's error is `headline`, optionally followed by
a blank line and technical details. VNC and SSH give a headline only; the core
report still adds the connection context.

## 3. Quick Connect resolution

- `data/ui/remmina_main.glade`: the search bar's child is now
  `box_quick_connect_outer` (vertical), holding `box_quick_connect` and the
  empty `box_quick_connect_resolution`.
- `src/remmina_main.c`: `remmina_main_qc_resolution_init()` fills that row
  (label, combo: initial window size / client resolution / the presets of
  `remmina_pref.resolutions` / Custom with width × height spin buttons);
  `remmina_main_qc_resolution_save()` writes every change to the preferences
  at once; `remmina_main_quickconnect()` puts `resolution_mode` and, for a
  custom size, `resolution_width` / `resolution_height` in the new profile.
- `src/remmina_pref.c` / `.h`: `quickconnect_resolution_mode`, `_width`,
  `_height` in `[remmina_pref]` (defaults: initial window size, 1280×720).
- `src/remmina_main.h`: the row's widgets.
- Quick Connect offers RDP, VNC and SSH only (`quick_connect_plugin_list`).

## 3b. Remotter's own look

The owner asked for an interface that does not look like Remmina.

- Main window (`data/ui/remmina_main.glade`, `src/remmina_main.c`):
  - Header bar title "Remotter"; the search toggle and the list/tree toggle
    are hidden. The quick connect bar is always shown:
    `remmina_main_on_action_search_toggle()` keeps search mode on.
  - The quick connect bar reads as a form: heading "Quick connect"
    (`label_quick_connect_heading`), protocol, address with a placeholder, a
    **Connect** button (`button_quick_connect`, `suggested-action`, clickable
    only when the address is not empty), then the resolution row.
  - `remmina_main_remotter_layout_init()`: CSS for the bar
    (`#remotter-quick-connect`, `.remotter-heading`, `.remotter-subheading`)
    and a "Saved connections" heading above the profile list.
  - Main menu: Multi password changer, Homepage and Wiki hidden (with Report
    Bug, Donations, Community from before).
- Connection window (`src/rcw.c`):
  - No icon toolbar on the side. `rcw_create_scrolled()` gives the window a
    `GtkHeaderBar` (connection name, kept in step with the window title) with
    one menu button; the toolbar is still created, hidden with
    `no_show_all`, and `rcw_set_toolbar_visibility()` never shows it.
  - `rcw_remotter_menu_popup()` builds the menu each time it opens, from the
    hidden tool items' state and sensitivity: Fullscreen, Fullscreen mode,
    Fit window, Dynamic resolution, Scale to window, Scaling, Use all monitors,
    View only, Grab keyboard, Send keys and tools, Connection settings,
    Switch tab, Duplicate, Take screenshot, Open main window, Minimize,
    Reconnect, Disconnect. Toggles set the tool item's state; actions emit
    its `clicked`, so upstream's handlers do the work.
  - The drop-down menus were split into builders the menu reuses:
    `rcw_fullscreen_option_menu_new()`, `rcw_scaler_option_menu_new()`,
    `rcw_switch_page_menu_new()`, `rcw_preferences_menu_new()`,
    `rcw_tools_menu_new()`.
  - Fullscreen: the floating bar holds the connection name and the same menu
    button; its icon toolbar is hidden.
  - Fit window computes the new size from the window and the scrolled area,
    not from the toolbar's size.
  - `rcw_toolbar_fullscreen()` asks the window, not the hidden tool item, for
    its `GdkWindow`.
  - New `priv` fields `toolitem_minimize`, `toolitem_reconnect`,
    `toolitem_disconnect`.
- Error panel and dialog: "Technical details" starts closed.

## 3c. History, Saved and Default user

- `src/remotter_history.c` / `.h` (new): every Quick Connect (from the bar or
  from History) is recorded in `$XDG_DATA_HOME/remotter/quickconnect-history.ini`,
  one group per "<protocol> <server>", with last use, count and resolution;
  newest 200 kept. No user names or passwords.
- `src/remmina_main.c`:
  - `remmina_main_quickconnect_open()` is the one way a Quick Connect opens:
    it builds the unsaved profile, applies the resolution and the default
    user, records History and opens the window. `remmina_main_quickconnect()`
    only validates the address and calls it.
  - Under the quick connect form, a `GtkStackSwitcher` with two tabs:
    **History** (shown at every start) and **Saved** (upstream's
    `scrolled_files_list`, moved into the stack). History is a list (server
    with protocol icon, protocol, resolution, last connected), filtered by
    the quick connect text, with Connect, Save to Saved…, Remove and Clear
    history. Double-click connects. Save to Saved… opens the profile editor
    filled in from the entry (name = server, default user name and domain).
  - Main menu: **Default user…** (`main.defaultuser`). Make default is
    hidden there and moved to Preferences.
  - `remmina_main_set_as_default_client()`: the old menu action's body,
    public, for Preferences.
- `src/remotter_default_user.c` / `.h` (new): one default user per protocol
  (RDP, VNC, SSH), each a hidden profile
  `$XDG_CONFIG_HOME/remotter/default-user-<protocol>.remmina` (mode 600), so
  the password goes to the keyring or is encrypted like any profile's. Keys:
  `username`, `password`, `domain` (RDP), `remotter_use_for_quickconnect`.
  The dialog has a tab per protocol; `remotter_default_user_apply()` fills
  a Quick Connect profile when the protocol's switch is on. If the server
  refuses, the usual login prompt appears.
- `src/remmina_file_editor.c`: a new profile that already has a name keeps it
  (upstream always wrote "Quick Connect").
- `src/remmina_file.c`: `remmina_file_get_datetime()` returns "Never" for a
  profile that was never connected (upstream showed 2009-10-16).
- `src/remmina_pref_dialog.c`: "Default application" row with **Make Remotter
  the default** at the bottom of the General tab (`grid_options`, row 16).

## 3d. Dark mode and the Flatpak

- `src/remotter_theme.c` / `.h` (new): reads `org.freedesktop.appearance
  color-scheme` from the settings portal (inside and outside the sandbox),
  follows its changes, and sets `gtk-application-prefer-dark-theme` when the
  desktop prefers dark or Preferences' dark theme is on
  (`remotter_theme_prefer_dark()` replaces `remmina_pref.dark_theme` in the
  four upstream `g_object_set` calls). When the desktop's GTK theme is not
  installed where Remotter runs (Yaru-dark inside the Flatpak), it names
  Adwaita, because GTK 3 drops the dark variant when it falls back.
  Started from `remmina_on_startup()`.
- `src/remmina_icon.c`: no `IconThemePath` for the tray icon inside the
  Flatpak: Ubuntu's AppIndicator extension then searches that path alone,
  which is a sandbox path, and showed "⋯". The exported icons are found
  without it.
- `CMakeLists.txt`: the git revision comes from `.remotter-git-revision` when
  there is no `.git` (written by `packaging/flatpak/source.sh`).

## 4. RDP, VNC and SSH only

- Deleted: `plugins/exec`, `gvnc`, `kwallet`, `python_wrapper`, `spice`,
  `telepathy`, `tool_hello_world`, `www`, `x2go`; their blocks in
  `plugins/CMakeLists.txt`.
- Unregistered but still compiled: SFTP (`remmina_sftp_plugin_register()` no
  longer called in `src/remmina.c`), Local Terminal (`src/remmina_ssh_plugin.c`),
  the VNC listener `VNCI` (`plugins/vnc/vnc_plugin.c`). The SSH terminal's
  "Open SFTP transfer…" menu entry and feature were removed.
- `WITH_FREERDP3` defaults to ON.

## 5. English only

- `po/` deleted; `add_subdirectory(po)` removed; `WITH_TRANSLATIONS` defaults
  to OFF. `GETTEXT_PACKAGE` is `remotter`.
- Desktop files and metainfo carry English only.

## 6. Rebranding

- App ID `org.remmina.Remmina` → `com.digitalku.remotter` everywhere in
  `src/`, `plugins/`, `data/`, `CMakeLists.txt`, including file names of icons,
  desktop files, metainfo and the GResource prefix.
- Program `remotter` (`set_target_properties(remmina PROPERTIES OUTPUT_NAME
  remotter)`), man pages installed as `remotter.1` and
  `remotter-file-wrapper.1`, `remotter-file-wrapper`, `remotter.pc`, headers
  in `include/remotter`.
- Directories: `REMOTTER_DIR_NAME` (`config.h.in`) replaces `"remmina"` in
  every `g_build_path()` for config, data, cache, plugins and themes; the
  legacy `~/.remmina` import now looks for `~/.remotter` (so Remmina's
  profiles are never copied in). Install dirs `<datadir>/remotter`,
  `<libdir>/remotter/plugins`.
- Autostart file `remotter-applet.desktop`, running `remotter -i`.
- Secret schema `com.digitalku.remotter.Password`.
- User-visible "Remmina" in C string literals and glade files → "Remotter"
  (URLs to Remmina's wiki and GitLab kept as they were).
- `G_LOG_DOMAIN` `remotter`.
- Version: `REMOTTER_VERSION` 0.1.0, shown in About with the base Remmina
  version (`REMOTTER_BASE_REMMINA_VERSION`).
- About: Digitalku copyright line above Remmina's, website
  github.com/digitalku/remotter.
- Desktop files, metainfo (`com.digitalku.remotter.appdata.xml`) rewritten.
- Icons come from the owner's logo kit (`remotter-logo-kit/`, the flat
  version) through `scripts/remotter-make-icons.py`; run it again after the
  kit changes, then rebuild. The app icon, at every size and as SVG, is
  `01 Symbol/remotter-symbol-color.svg`: the monitor alone, without the tile
  of `04 App icon` (the owner's choice). The symbolic icon is
  `01 Symbol/…-black.svg`, the tray icon
  (`<N>x<N>/status/com.digitalku.remotter-status.svg`) `01 Symbol/…-white.svg`.
  The protocol and action icons are still upstream's.
- The app icon is also compiled into the program (`src/CMakeLists.txt`
  `RESOURCE_LIST`) and added to the icon theme in `remmina_on_startup()`
  (`gtk_icon_theme_add_resource_path`), so a build-tree run shows it.
- The main window's header shows the logo beside "Remotter"
  (`remmina_main_remotter_layout_init()`).
- `src/remmina_icon.c`: the tray icon gets `app_indicator_set_icon_theme_path()`
  with `<datadir>/icons`, because the shell that draws it only knows the
  installed icon themes (from a build tree it showed "⋯").
- `src/remmina_icon.c`: the tray icon name buffer was 29 bytes for a
  29-character name plus terminator (upstream overflow once renamed); now 64.

## 7. No contact with remmina.org

- `WITH_NEWS`, `WITH_STATS`, `WITH_TIP` default to OFF.
- `remmina_info_schedule()` is not called (`src/remmina.c`).
- Main menu: Report Bug, Donations and Community hidden (glade); Homepage opens
  github.com/digitalku/remotter.
- Still present, only on explicit use: Tools → Plugins lists downloadable
  plugins from plugins.remmina.org.
