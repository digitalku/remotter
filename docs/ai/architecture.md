# Map of the code

Only the parts Remotter's work touches. File names keep upstream's
`remmina_` prefix.

## Start-up

- `src/remmina.c`: `main()`, the `GtkApplication` (`com.digitalku.remotter`),
  command-line options, `remmina_on_startup()` (loads plugins, preferences,
  the tray icon; the built-in SSH protocol is compiled out, no libssh).
- `src/remmina_exec.c`: what each command-line action does (open main window,
  connect to a file or URI, quit).
- `src/remmina_pref.c` / `.h`: the global `remmina_pref` struct, loaded from
  and saved to `~/.config/remotter/remmina.pref` (`[remmina_pref]` group).
  `remmina_pref_save()` writes the whole file.

## Main window

- `data/ui/remmina_main.glade` + `src/remmina_main.c` / `.h`: the profile list,
  the Quick Connect bar (protocol combo, address entry, Remotter's resolution
  row) and the menus. `remmina_main_quickconnect()` builds an unsaved
  `RemminaFile` and opens it.
- UI files are compiled into the binary as GResources under
  `/com/digitalku/remotter/src/../data/ui/` (`src/CMakeLists.txt`).

## Profiles

- `src/remmina_file.c` / `.h`: a `RemminaFile` is a key/value set (keyfile
  group `remmina`), saved as `*.remmina` in `~/.local/share/remotter`.
  Common keys: `name`, `protocol`, `server`, `username`, `domain`,
  `resolution_mode` (`RemminaProtocolWidgetResolutionMode` in
  `src/include/remmina/types.h`), `resolution_width`, `resolution_height`,
  `ssh_tunnel_*` (unused: no SSH tunnel in Remotter). RDP keys include
  `security` and `tls-seclevel`.
- `src/remmina_file_editor.c`: the profile editor; plugin settings are drawn
  from each plugin's `RemminaProtocolSetting` arrays.
- `src/remmina_file_manager.c`: the data folder and listing profiles.

## Connection window and errors

- `src/rcw.c`: the connection window (tabs, toolbar, fullscreen). One
  `RemminaConnectionObject` per connection. `rco_on_disconnect()` shows the
  error panel when the protocol widget has an error;
  `rcw_open_from_file_full()` shows the error dialog when setup fails.
- `src/remmina_protocol_widget.c`: between the window and a protocol plugin.
  `remmina_protocol_widget_set_error()` stores the message (also through
  `remmina_plugin_service->protocol_plugin_set_error`), `..._get_error_message()`
  reads it. Computes the remote size from `resolution_mode`
  (`remmina_protocol_widget_update_remote_resolution()`).
- `src/remmina_message_panel.c`: the panels shown over a connection: progress,
  message, question, authentication, and Remotter's
  `remmina_message_panel_setup_error()`.
- `src/remotter_error_report.c`: builds, saves and shows full error reports.
- `src/remotter_history.c`: the Quick Connect history file.
- `src/remotter_default_user.c`: the per-protocol default user, as hidden
  profiles in the config folder, and Preferences' Login tab (Windows login
  screen switch and the default users).

## Plugins

- `src/include/remmina/plugin.h`: the plugin API. `RemminaPluginService` is
  the table of core functions plugins call; `RemminaProtocolPlugin` is what a
  protocol plugin registers. Adding to `RemminaPluginService` changes the ABI;
  all plugins are built in-tree, so that is acceptable, but prefer not to.
- `src/remmina_plugin_manager.c`: loads `*.so` from
  `<libdir>/remotter/plugins` and `~/.config/remotter/plugins`.
- `src/remmina_ssh_plugin.c` (+ `remmina_ssh.c`, `remmina_sftp*`): SSH, kept
  for upstream merges but compiled out (`WITH_LIBSSH=OFF`, `WITH_VTE=OFF`).
- `src/remotter_autodetect.c`: Quick Connect's Auto protocol (RDP or VNC).
- `plugins/vnc/`: VNC through libvncclient.
- `plugins/secret/`: password storage in the desktop keyring (libsecret).
- `plugins/rdp/`: RDP through FreeRDP 3.
  - `rdp_plugin.c`: settings from the profile to `rdpSettings`
    (`remmina_rdp_main()`), connecting, the main loop
    (`remmina_rdp_main_loop()`), the error switch after `freerdp_connect()`,
    the plugin's settings lists (`tls_seclevel`, `security_list`, …) and
    `remmina_plugin_entry()`.
  - `rdp_plugin.h`: `rfContext` (`struct rf_context`), the per-connection
    state.
  - `rdp_errors.c`: Remotter's FreeRDP log capture and error details.
  - `rdp_cliprdr_files.c`: copy and paste of files over the RDP clipboard,
    both ways (`rdp_cliprdr.c` calls it); remote files are downloaded into
    `~/.cache/remotter/clipboard/` on paste.
  - `rdp_event.c`, `rdp_graphics.c`, `rdp_cliprdr.c`, `rdp_channels.c`,
    `rdp_monitor.c`, `rdp_file.c` (.rdp import/export), `rdp_settings.c`
    (the RDP page of Preferences).
- The RDP plugin runs `remmina_rdp_main()` on its own thread
  (`remmina_rdp_main_thread()`); UI work goes back to the main thread through
  `remmina_rdp_event_queue_ui_*`. Setting the error message from that thread
  is fine (it only stores a string); building widgets there is not.

## Build

- `CMakeLists.txt`: version, app ID, install dirs, options.
- `config.h.in`: `VERSION`, `REMMINA_APP_ID`, `GETTEXT_PACKAGE`,
  `REMOTTER_DIR_NAME`, runtime dirs.
- `plugins/CMakeLists.txt`: which plugins are built (RDP needs FreeRDP 3
  found by CMake; VNC needs libvncserver).
- `data/desktop/CMakeLists.txt`: icons, desktop files, metainfo, the file
  wrapper.
