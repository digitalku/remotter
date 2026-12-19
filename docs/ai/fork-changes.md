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

Level 0 alone stopped being enough with FreeRDP 3.34, which sets
`FreeRDP_TLSMinVersion` to TLS 1.2 by default: an unpatched Windows 7 (TLS 1.0
only) then fails with `ERRCONNECT_TLS_CONNECT_FAILED` right after negotiation.
So at level 0, `remmina_rdp_main()` also lowers `FreeRDP_TLSMinVersion` to
TLS 1.0 (`REMOTTER_TLS1_VERSION` in `rdp_plugin.h`); the handshake still uses
the highest version both sides support. Levels 1 and up keep FreeRDP's
minimum. The error report shows a "TLS versions:" line, and its TLS hint
(`rdp_errors.c`) says whether the level or the minimum version was the
obstacle.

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
  protocol, server, user, what Auto found, resolution and this computer (OS,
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
a blank line and technical details. VNC gives a headline only; the core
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
- Quick Connect offers Auto, RDP and VNC (`quick_connect_plugin_list`, and
  the Auto entry, 3f).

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
  - The window grows to show the whole remote screen:
    `rcw_remotter_grow_to_desktop()`, scheduled 300 ms after `connect` and
    after `desktop-resize` (`rcw_remotter_schedule_grow()`,
    `priv->remotter_grow_eventsource`). It uses the same size sum as Fit
    window, clamped to the monitor's work area, and only grows. Skipped when
    the window is maximized, tiled or fullscreen, and when the remote screen
    is scaled or follows the window (dynamic resolution).
  - `rcw_toolbar_fullscreen()` asks the window, not the hidden tool item, for
    its `GdkWindow`.
  - `rcw_ftb_multimon_move_toolbar()` returns before asking for the display
    of a floating toolbar that does not exist (upstream gave a Gtk-CRITICAL
    on every connection in a window).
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
  - `remmina_main_quickconnect_clear()`: once a Quick Connect has started
    (from the bar or from History) the address field is emptied, because
    its text filters History: left there, History showed only that server
    until the next start. After Auto, only while the field still holds the
    address it looked at (`qc_detect_text`), so text typed meanwhile stays.
  - Main menu: Make default is hidden there and moved to Preferences. (The
    menu's Default user… was removed: it is Preferences → Login now, 3e.)
  - `remmina_main_set_as_default_client()`: the old menu action's body,
    public, for Preferences.
- `src/remotter_default_user.c` / `.h` (new): one default user per protocol
  (RDP, VNC), each a hidden profile
  `$XDG_CONFIG_HOME/remotter/default-user-<protocol>.remmina` (mode 600), so
  the password goes to the keyring or is encrypted like any profile's. Keys:
  `username`, `password`, `domain` (RDP), `remotter_use_for_quickconnect`.
  Edited in Preferences → Login (3e), a tab per protocol;
  `remotter_default_user_apply()` fills a Quick Connect profile when the
  protocol's switch is on. If the server refuses, the usual login prompt
  appears.
- `src/remmina_file_editor.c`: a new profile that already has a name keeps it
  (upstream always wrote "Quick Connect").
- `src/remmina_file.c`: `remmina_file_get_datetime()` returns "Never" for a
  profile that was never connected (upstream showed 2009-10-16).
- `src/remmina_pref_dialog.c`: "Default application" row with **Make Remotter
  the default** at the bottom of the General tab (`grid_options`, row 16).

## 3f. Quick Connect's Auto protocol

- `src/remotter_autodetect.c` / `.h` (new): `remotter_autodetect_start()`
  opens a TCP connection (GIO, async, 5 s for connecting and 5 s for the
  answer), sends an X.224 Connection Request and reads the first bytes:
  `RFB` is VNC (the server speaks first), `03 00` (TPKT) is RDP. Without a
  port it probes 3389 and 5900 at once, and RDP on 3389 decides at once;
  with a port it probes that port. Nothing recognised: RDP, so the RDP error
  report shows the failure. The note it returns says what each probe found.
  `RDP_DEFAULT_PORT` / `VNC_DEFAULT_PORT` can be overridden at compile time
  for testing.
- `src/remmina_main.c`: an "Auto" entry (id `AUTO`) first in the protocol
  list, selected at every start whatever was picked last (the owner's
  choice; `last_quickconnect_protocol` is still saved but not used to
  select). Connect with Auto
  runs `remmina_main_qc_detect_begin()` (button "Detecting…", protocol list
  and button insensitive) and `remmina_main_qc_detect_done()` opens the
  connection with the protocol found. `remmina_main_quickconnect_open()`
  stores the note as `remotter_autodetect` in the unsaved profile; History
  records the protocol found. The protocol is saved by combo id now.
  Closing the main window cancels a detection.
- `src/remotter_error_report.c`: an "Auto:" row with that note.

## 3e. Preferences → Login: RDP login in Remotter, and default users

- `src/remotter_default_user.c`: `remotter_login_prefs_new()` builds the
  tab: **Enter the RDP login in Remotter** (on by default: upstream's
  behaviour, NLA and the credentials form) with an explanation of on and
  off, then the default user per protocol (the old Default user dialog's
  pages). Off means the Windows login screen (below). While the switch is
  off, the RDP page is greyed out with a note. `remotter_login_prefs_save()`
  stores both when Preferences closes. `remotter_default_user_apply()` and
  `_get_names()` give nothing for RDP while the switch is off.
- `src/remmina_pref_dialog.c`: the tab is inserted right after General
  (`priv->remotter_login_page`); a tab number passed in (`-p N`, the
  `app.preferences` action) still means upstream's tab. Saved from
  `remmina_pref_on_dialog_destroy()` before `remmina_pref_save()`.
- `src/remmina_pref.c` / `.h`: `remotter_rdp_login_in_app` in
  `[remmina_pref]`, TRUE when missing.
- `plugins/rdp/rdp_plugin.c`: `rfi->remotter_windows_login` is TRUE when
  `remotter_rdp_login_in_app` is `false` (read with `pref_get_value()` in
  `remmina_rdp_main()`). Then:
  - NLA and EXT security off; automatic negotiation or NLA-only become
    RDP + TLS with negotiation (a profile set to TLS or RDP keeps it).
  - `remmina_rdp_authenticate_ex()` returns TRUE for `AUTH_TLS` / `AUTH_RDP`
    without the credentials form; FreeRDP then goes on with no credentials
    (`AUTH_NO_CREDENTIALS`) and Windows shows its login screen.
  - `FreeRDP_AutoLogonEnabled` only when the profile has a password, so a
    saved user name without password is filled in on the login screen.
  - A user name and password saved in a profile are still sent.
- **Accept RDP server certificates without asking** (off by default), the
  second switch in the tab: `remotter_rdp_ignore_certificate` in
  `[remmina_pref]`; `remmina_rdp_main()` reads it with `pref_get_value()`
  (`rfi->remotter_ignore_certificate`) and sets `FreeRDP_IgnoreCertificate`
  over the profile's `cert_ignore`, so FreeRDP skips the check and Remotter's
  certificate questions. The report's "Ignore certificate:" says
  "(Preferences → Login)" then.
- `plugins/rdp/rdp_errors.c`: a "Login:" line in the details; for
  `ERRCONNECT_HYBRID_REQUIRED_BY_SERVER` (FreeRDP 3.31+, defined if missing)
  and failed security negotiation with the switch off, a hint that names the
  switch and the VPS's NLA setting; with it on, HYBRID_REQUIRED (a profile
  set to TLS or RDP) gets its own hint.
  The CONNECT_CANCELLED hint points to Preferences → Login.
- Connection stage in the report: FreeRDP sets its state back to INITIAL
  when `freerdp_connect()` fails, so `remmina_rdp_pre_connect()` subscribes
  to its `StateChanged` event (FreeRDP 3.27+) and keeps the furthest state
  in `rfi->remotter_max_state`; `rfi->remotter_in_session` is set when the
  main loop starts. The report shows "Stage reached:", and
  CONNECT_FAILED / CONNECT_TRANSPORT_FAILED get hints by stage: refused
  (negotiation not finished), accepted then closed during setup (with the
  login switch hint), or lost during the session. "Requested protocols" /
  "Server chose" say "(not recorded)" past negotiation instead of "did not
  start".

## 3g. Screenshots

- `data/desktop/com.digitalku.remotter.appdata.xml` lists screenshots at
  `https://flatpak.digitalku.com/screenshots/com.digitalku.remotter/<version>/`
  (main, login, saved). The files live in digitalku-flatpak's
  `site/screenshots/`, which `upload.sh` sends with the site. A new set goes
  in a new version folder, so caches never show an old picture under a new
  name. They are dark-theme Broadway captures (the canvas, saved as PNG from
  the browser) with documentation addresses, on the README's gradient. The
  owner's rule: no error report in a store screenshot.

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

## 3h. Close confirmation with "Don't ask again"

- `src/rcw.c`: `remotter_confirm_close()` shows the close question (one or
  several open connections) with a "Don't ask again" check box; ticking it
  and answering Yes sets `remmina_pref.confirm_close` to FALSE and saves the
  preferences. `rcw_delete()` now asks only when `confirm_close` is on, for
  several connections too (upstream always asked for several).
- `data/ui/remmina_preferences.glade`: the General tab's switch for
  `confirm_close` reads "Ask before closing a connection" (upstream:
  "Confirm before closing multiple tabs", which was wrong), so the question
  can be turned back on there.

## 3i. Copy and paste of files over RDP, both ways

Upstream copied text and images only: `remmina_rdp_cliprdr_server_file_contents_*`
were stubs that were never hooked up, and a local `text/uri-list` went to the
server as Remmina's private `CB_FORMAT_TEXTURILIST`, which Windows ignores.

- `plugins/rdp/rdp_cliprdr_files.c` / `.h` (new):
  - Capabilities: the server's general flags are kept
    (`clipboard->server_clip_flags`); when they have
    `CB_STREAM_FILECLIP_ENABLED`, Remotter announces
    `CB_STREAM_FILECLIP_ENABLED | CB_FILECLIP_NO_FILE_PATHS |
    CB_HUGE_FILE_SUPPORT_ENABLED` (no clip data locking).
  - This computer → remote: when the local clipboard has files
    (`x-special/gnome-copied-files`, the portal types, or `text/uri-list`
    with `file:` URIs), the client format list gets `FileGroupDescriptorW`
    (id `0xC0F0`). When the server asks for it,
    `remotter_cliprdr_files_local_file_list()` reads the URIs (in the
    Flatpak through `application/vnd.portal.filetransfer`, since
    `text/uri-list` holds host paths), walks folders, builds the
    `FILEDESCRIPTORW` list and keeps the paths in `clipboard->local_files`;
    `remotter_files_contents_request()` answers the server's FileContents
    SIZE and RANGE requests from that list on the channel thread.
  - Remote → this computer: a server `FileGroupDescriptorW` is offered to
    GTK as `x-special/gnome-copied-files` and `text/uri-list`. On paste the
    list is fetched like any format, then `remotter_cliprdr_files_paste()`
    downloads every file with FileContents RANGE requests of 1 MiB into
    `~/.cache/remotter/clipboard/<date-time>-XXXXXX/` (a nested main loop,
    as upstream does for text), keeps the modification times, and pastes the
    top-level entries. A second paste of the same copy uses the download.
    Downloads older than an hour are removed when the next one starts.
    Names from the server with empty parts, `.` or `..` are refused.
  - Failures show a dialog with the reason (file refused or not sent within
    30 s, connection lost, a name Windows does not allow, a file of 2 GB or
    more when the server lacks huge-file support, unreadable local files) and
    go to the log. Not when the user closed the connection.
  - FreeRDP's own file context (`client_cliprdr_file.h`) is not used: with
    FUSE (Ubuntu's FreeRDP) it mounts an empty folder in `/tmp` for every
    connection, left mounted when Remotter is killed; the Flatpak's FreeRDP
    has no FUSE. So there is no FUSE in either build.
- `plugins/rdp/rdp_cliprdr.c`: calls into the above (capabilities, server
  format list, format data response, paste, client format list, the server's
  data request, init and free); `remmina_rdp_cliprdr_cached_clipboard_free()`
  frees a file list and bumps `srv_data_generation`, which stops a download
  whose list was replaced.
- `plugins/rdp/rdp_plugin.c`: `remmina_rdp_close_connection()` stops a
  download; `rf_auto_reconnect()` stops it as "connection lost";
  `complete_cleanup_on_main_thread()` waits (returns `G_SOURCE_CONTINUE`)
  while a download's nested main loop still uses `rfi`. The format data
  response sent to the server is now freed after sending (upstream leaked it).
- `plugins/rdp/rdp_plugin.h`: the new `rf_clipboard` fields.

## 3j. Hide the main window while connected

The owner asked for Windows Remote Desktop's behaviour as an option: once
connected, the main window goes away, and it comes back when the remote
session's window closes. Off by default.

- `src/remmina_pref.c` / `.h`: `remotter_hide_main_on_connect` in
  `[remmina_pref]`, FALSE when missing.
- `data/ui/remmina_preferences.glade`: General tab, row 15, "Hide the main
  window while connected" (`switch_options_remotter_hide_main`, with a
  tooltip); "Ask before closing a connection" moved to row 16.
  `src/remmina_pref_dialog.c` / `.h` read and store it; "Default
  application" moved from row 16 to 17.
- `src/remmina_main.c` / `.h`:
  - `remotter_main_hide_for_connection()` hides (not destroys) the main
    window when the option is on and the window exists and is visible, and
    remembers its position. The Quick Connect form keeps its state.
  - `remotter_main_restore_after_connections()` schedules an idle check:
    when no `RemminaConnectionWindow` is left in the widget pool, the main
    window is moved back and presented. On idle because the closing window
    is still in the pool, and because switching to or from fullscreen
    replaces one connection window with another.
  - `remmina_main_on_destroy_event()` forgets the hidden state, so a main
    window the user closed meanwhile is not recreated.
- `src/rcw.c`:
  - `rco_on_connect()` calls the hide function on the first "connect" of a
    connection (`cnnobj->remotter_connected_once`), so a reconnect does not
    hide a main window the user opened again.
  - `rcw_destroy()` calls the restore function for every connection window.
  - The setup error dialog of `rcw_open_from_file_full()` gets no parent
    when the main window is hidden.

Behaviour in the edge cases:

- A connection that fails before connecting never hides the main window.
- A session that drops, or fails after connecting, keeps its window with
  the error panel (the full report); the main window comes back only after
  that window is closed, so the report is never hidden by it.
- Several connections: hidden at the first success, shown again when the
  last connection window closes (a window still showing an error panel
  counts as open).
- The tray icon, the connection menu's "Open main window" and starting
  `remotter` again show it at any time (`REMMINA_COMMAND_MAIN`); closing the
  last connection then leaves it as it is.
- Started with `remotter -c …`, or with the main window closed: nothing is
  hidden and no main window is created; quitting after the last connection
  is upstream's rule (`remmina_application_condexit()`), unchanged.
- The hidden main window still counts as open for
  `remmina_application_condexit()`, so Remotter does not quit while it is
  hidden, even without a tray icon.

## 3k. "Save to Saved connections" in the login form

Upstream's login panel has a "Save password" switch that is greyed out for
an unsaved connection (Quick Connect sets `disablepasswordstoring`), so it
could never be used from Quick Connect. The owner asked for a switch that
saves the connection instead.

- `src/remmina_protocol_widget.c` / `.h`:
  `remotter_protocol_widget_offers_save_profile()` is TRUE for an unsaved
  connection (no filename, not `prevent_saving`: Quick Connect, History,
  `remotter -c`), except in kiosk mode or while editing profiles is locked
  behind the primary password. Then `remmina_protocol_widget_dialog_mt_setup()`
  adds the save flag to the auth panel, labels the switch **Save to Saved
  connections** (with a tooltip) and turns it off. A saved connection keeps
  upstream's "Save password". The plugins are unchanged: with the switch on
  they put the password into the (unsaved) profile as for "Save password".
  `remotter_protocol_widget_save_as_profile()` says the switch was on.
- `src/rcw.c`: `rco_remotter_save_as_profile()`, called from
  `rco_on_connect()` (so only after the login succeeded, once per
  connection: `cnnobj->remotter_saved_as_profile`), copies the settings into
  a new profile (name = server when empty, `disablepasswordstoring=0`,
  without `remotter_autodetect`), with `remmina_file_generate_filename()`;
  when that file exists, `-2`, `-3`… is added, so an existing saved
  connection is never overwritten. It saves it (password to the keyring or
  encrypted), refreshes the tray menu and calls `remotter_main_reload_saved()`
  (`src/remmina_main.c`). The open connection stays unsaved.
- `src/remmina_message_panel.c` / `.h`: `remotter_message_panel_set_save_label()`;
  a save switch that cannot be used (a saved profile with "Don't remember
  passwords") is hidden instead of greyed out.

## 4. RDP and VNC only

- No SSH at all: `CMakeLists.txt` declares `option(WITH_LIBSSH … OFF)` and
  `option(WITH_VTE … OFF)` before `src/` and `plugins/` look for them, so
  upstream's `HAVE_LIBSSH` / `HAVE_LIBVTE` guards compile out the SSH
  protocol, the SSH tunnel (profile editor tab, protocol widget), SFTP and
  the terminal. The Flatpak builds neither libssh nor VTE and has no
  `--socket=ssh-auth`.
- `src/remmina_pref_dialog.c`: the SSH options and Terminal tabs are hidden;
  upstream's no-VTE/no-libssh code set `alignment_terminal` /
  `alignment_ssh` insensitive, which the glade file lacks (Gtk-CRITICAL):
  now only when they exist.
- `src/remmina_main.c`: History hides entries whose protocol is not there
  (older SSH entries); the "Make default" mime list has no SPICE.
- `src/remotter_error_report.c`: no "SSH tunnel:" row.
- Desktop files: no `ssh` keyword or `x-scheme-handler/ssh`. `--help` shows
  RDP and VNC examples only.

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
- Version: `REMOTTER_VERSION` (0.2.0), shown in About with the base Remmina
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
