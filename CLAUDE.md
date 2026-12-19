# CLAUDE.md — Remotter

Remotter is Digitalku's fork of **Remmina 1.4.41** (GTK 3, C, CMake), used by
customer service to check customers' VPSes. It will be published on the
Digitalku Flatpak remote (`../digitalku-flatpak`), not on Flathub.

Read this file, then `docs/ai/fork-changes.md` before changing anything.
`docs/ai/architecture.md` is the map of the code that matters.

## What Remotter is

- **Protocols: RDP and VNC only.** SSH is gone entirely: the build has
  `WITH_LIBSSH=OFF` and `WITH_VTE=OFF` (defaults in `CMakeLists.txt`), so
  there is no SSH protocol, SSH tunnel or SFTP. SPICE, WWW, X2Go, GVNC, EXEC,
  KWallet, the Python wrapper, Telepathy, Local Terminal and the VNC listener
  were removed or unregistered. Do not bring them back unless asked.
- **Preferences → Login → "Accept RDP server certificates without asking"**
  (off by default) sets FreeRDP's IgnoreCertificate for every RDP connection.
- **Quick Connect's Auto protocol** (selected at every start): `src/remotter_autodetect.c`
  probes the address (no port: 3389 and 5900 at once; with a port: that
  port) and picks RDP or VNC; when nothing answers it tries RDP, and the
  error report's "Auto:" line says what the probes found.
- **English only.** `po/` was deleted and the build has no translations.
  Keep `_()` around user-visible strings anyway (upstream style), but never add
  `.po` files or `Name[xx]=` lines.
- **RDP defaults to TLS security level 0**, so Windows 7 / Server 2008 R2
  connect without editing the profile (`REMOTTER_DEFAULT_TLS_SECLEVEL`).
- **Errors are shown in full.** A failed or dropped connection shows a report
  with error codes, the server's reason, settings, the FreeRDP log and hints,
  with a *Copy report* button, and appends it to
  `~/.local/share/remotter/connection-errors.log`. This is the feature the
  owner cares most about: never shorten or hide error information.
- **Quick Connect has a resolution row** under the address bar, saved in the
  preferences and restored on the next start, and a **Connect** button.
- **Files copy and paste over RDP, both ways** (`plugins/rdp/rdp_cliprdr_files.c`):
  files copied in Files go to Windows Explorer, and files copied in Windows
  are downloaded into `~/.cache/remotter/clipboard/` when pasted. No FUSE.
  VNC copies text only.
- **History, Saved, Default user.** Under the quick connect form, History
  (default tab, every Quick Connect) and Saved (profiles); a History entry can
  be saved as a profile, and the login form of an unsaved connection has
  "Save to Saved connections" (saved once the login succeeds). Preferences → Login sets a user name and password
  per protocol that Quick Connect and History use.
- **Preferences → Login → "Enter the RDP login in Remotter" (on by
  default).** On: Remotter's credentials form / default user, with NLA.
  Off: RDP connects without NLA and without that form, so the server's own
  Windows login screen appears, and the RDP default user is not used.
  Servers that require NLA refuse that, and the error report says so.
- **Preferences → General → "Hide the main window while connected"** (off
  by default): the main window is hidden after a connection succeeds and
  shown again when the last connection window closes (after an error panel
  is closed too). See `docs/ai/fork-changes.md` 3j.
- **It must not look like Remmina.** The main window is a quick connect form
  above "Saved connections"; the connection window has a header bar with one
  menu button instead of the icon toolbar on the side (fullscreen: the same
  button in the floating bar). Keep new UI in that direction: few visible
  controls, the rest behind the menu.
- **Nothing contacts remmina.org**: news, stats, tips and the periodic
  handshake are off; Report Bug, Donations and Community are hidden.

## Identity (fixed, do not change casually)

| What | Value |
| --- | --- |
| App ID / GApplication / icon prefix | `com.digitalku.remotter` |
| GResource prefix | `/com/digitalku/remotter/src` |
| Program | `remotter` (CMake target is still `remmina`, `OUTPUT_NAME remotter`) |
| Config / data / cache dirs | `~/.config/remotter`, `~/.local/share/remotter`, `~/.cache/remotter` (`REMOTTER_DIR_NAME`) |
| Plugin dir | `<libdir>/remotter/plugins` |
| Data dir | `<datadir>/remotter/` |
| Secret schema | `com.digitalku.remotter.Password` |
| Version | `REMOTTER_VERSION` in `CMakeLists.txt` (0.2.0); Remmina's stays in `project()` |

Remotter must never read or write Remmina's own settings, profiles or
keyring entries, and must be able to run beside an installed Remmina.

## Conventions

- **Keep upstream names in code.** Files, functions and types stay
  `remmina_*` / `Remmina*` so upstream fixes can still be merged. Only strings
  the user sees, identifiers that would collide with an installed Remmina, and
  network endpoints were renamed.
- **Mark every fork change** with a `Remotter:` comment, and new files with the
  `remotter_` prefix (`src/remotter_error_report.c`, `plugins/rdp/rdp_errors.c`).
  Add each change to `docs/ai/fork-changes.md`.
- New user-visible text is English, plain and specific. Error text says what
  happened and what to check.
- Never put passwords in an error report or a log.
- Commit only when the owner asks. Commit messages in English, ending at the body (no `Co-Authored-By`). The branch is `main` (GitHub: digitalku/remotter).
- Conversation with the owner is in Indonesian; code, comments and docs are in
  English.

## Building and running locally (Ubuntu 26.04)

Build dependencies (the owner installs them, with sudo):

```sh
sudo apt install cmake ninja-build gettext scdoc freerdp3-dev \
  libsodium-dev libjson-glib-dev libsecret-1-dev \
  libsoup-3.0-dev libcurl4-openssl-dev libvncserver-dev \
  libayatana-appindicator3-dev libgcrypt20-dev libgtk-3-dev libxkbfile-dev \
  libcups2-dev libavahi-ui-gtk3-dev libssl-dev libfuse3-dev
```

Build into `build/` and install into `scratch/install` (both git-ignored),
so nothing touches the system:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_INSTALL_PREFIX="$PWD/scratch/install" -DWITH_ICON_CACHE=OFF \
  -DWITH_UPDATE_DESKTOP_DB=OFF
ninja -C build install
XDG_DATA_DIRS="$PWD/scratch/install/share:$XDG_DATA_DIRS" scratch/install/bin/remotter
```

The plugin path is compiled in, so run the installed binary, not
`build/src/remotter`. `remotter --help` lists the options; `G_MESSAGES_DEBUG=all`
gives debug output. FreeRDP's log also goes to stderr.

Checking a change: build with no new warnings in the files you touched, run
it, and for RDP errors try an address with nothing listening (connection
refused), a wrong password, and a Windows 7 host if one is available.

**The owner's installed copy** lives in `~/.local` (so it is in Activities,
with its icon and tray icon), built from `scratch/build-home`:

```sh
ninja -C scratch/build-home install          # update it after a change
gtk-update-icon-cache -f -t ~/.local/share/icons/hicolor   # after icon changes
ninja -C scratch/build-home uninstall        # remove it
gtk-update-icon-cache -f -t ~/.local/share/icons/hicolor   # after uninstall too
```

Without that last refresh the stale cache still lists the removed
`com.digitalku.remotter` icons, so GTK and the shell look for them in
`~/.local` and show no icon at all, even for the Flatpak.

`~/.local/share/icons/hicolor/icon-theme.cache` exists on this laptop (made
by another app); without refreshing it, GTK and the shell keep the old icons.
A running Remotter keeps the icons it loaded: quit (☰ → Quit) and start again.

It shares `~/.config/remotter` and `~/.local/share/remotter` with the build
in `scratch/install`, and the same app ID: only one of them runs at a time.

**Seeing the UI from an assistant session**: run GTK's Broadway backend and
open `http://127.0.0.1:8085` in the browser pane. Use throwaway XDG dirs so
the owner's real settings are untouched:

```sh
broadwayd :5 &          # in the background
T=$PWD/scratch/test-home; mkdir -p $T/{config,data,cache}
GDK_BACKEND=broadway BROADWAY_DISPLAY=:5 XDG_CONFIG_HOME=$T/config \
  XDG_DATA_HOME=$T/data XDG_CACHE_HOME=$T/cache \
  XDG_DATA_DIRS="$PWD/scratch/install/share:/usr/share" scratch/install/bin/remotter &
scratch/install/bin/remotter -c rdp://127.0.0.1:3399   # same env: opens in the running instance
```

If the owner's own Remotter is running, a second launch only forwards to it
(and raises their window): add `--gapplication-app-id=com.digitalku.remotter.test`
to run a separate instance.

Broadway's limits: combo and menu popups do not draw (and a broken popup can
keep the input grab, so clicks elsewhere seem dead: open a fresh window),
`type` text does not arrive (send single `key` presses; `.` works, `:` does
not), and there is no monitor, so "initial window size" becomes 0x0 and FreeRDP refuses it
(use a profile with a fixed `resolution_width`/`height`). Give the test
instance its own app ID (`--gapplication-app-id=com.digitalku.remotter.broadway`),
never `.test`, which the owner uses for their own local run. Stop only that
instance: kill a `pgrep -x remotter` PID after checking that
`/proc/<pid>/cmdline` holds that app ID. Never `kill $(pgrep -x remotter)` or
"every PID but one": the owner may have started a Remotter meanwhile, and it
gets killed (it happened). Never `pkill -f`/`pgrep -f` with a pattern that is
in your own command line (it matches the shell and kills it). On this laptop,
ports 3389 and 3390 are GNOME Remote Desktop, a real RDP server; port 3399 is
free for "connection refused".

## Icons

The owner's logo kit is `remotter-logo-kit/`. After it changes:
`python3 scripts/remotter-make-icons.py`, then rebuild (the app icon is also
compiled into the program). Never hand-edit the generated icons.

## Flatpak

Published on the Digitalku remote (`../digitalku-flatpak`, its RELEASING.md
has the whole sequence; never Flathub). In this repository:

- `packaging/flatpak/com.digitalku.remotter.yml`: GNOME 51 runtime; builds
  libayatana-appindicator (Flathub's shared-modules recipe, copied into
  `packaging/flatpak/shared-modules/`), libsodium, LibVNCServer and
  FreeRDP 3 (library only, internal MD4/RC4 so NLA needs no OpenSSL legacy
  provider), then Remotter (no libssh, no VTE).
- `packaging/flatpak/build-local.sh`: the working tree, installed for the
  user from the remote `remotter-local`.
- `packaging/flatpak/build-release.sh`: a tagged release (`v<REMOTTER_VERSION>`,
  clean tree, a `<release>` of that version in
  `data/desktop/com.digitalku.remotter.appdata.xml`) into
  `scratch/flatpak/repo`, then prints the `publish.sh` command.
- A release: raise `REMOTTER_VERSION` in `CMakeLists.txt`, add the
  `<release>` at the top of the metainfo, commit "Release X.Y.Z", tag
  `vX.Y.Z`, `build-release.sh`, then digitalku-flatpak's RELEASING.md from
  step 3. Commit messages end at the body: no `Co-Authored-By` line.
- Upstream's `flatpak/` directory is Remmina's own manifest, for reference.
