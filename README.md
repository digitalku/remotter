<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
    <img alt="Remotter" src="docs/images/logo-light.svg" width="420">
  </picture>
</p>

<p align="center">
  <b>The remote desktop client for checking customers' servers.</b><br>
  RDP and VNC, found automatically, Windows 7 out of the box, and an error report that tells you <i>why</i>.
</p>

<p align="center">
  <a href="https://flatpak.digitalku.com/com.digitalku.remotter.flatpakref"><img alt="Install from flatpak.digitalku.com" src="https://img.shields.io/badge/Flatpak-flatpak.digitalku.com-4F46E5?logo=flatpak&logoColor=white"></a>
  <a href="https://github.com/digitalku/remotter/releases/tag/v0.2.0"><img alt="Version 0.2.0" src="https://img.shields.io/badge/version-0.2.0-22D3EE"></a>
  <img alt="Linux" src="https://img.shields.io/badge/platform-Linux-A855F7?logo=linux&logoColor=white">
  <a href="COPYING"><img alt="GPL-2.0-or-later" src="https://img.shields.io/badge/license-GPL--2.0--or--later-6366F1"></a>
</p>

<p align="center">
  <img alt="Remotter: Quick connect with Auto and History, and the Login preferences" src="docs/images/hero.png" width="900">
</p>

---

Remotter is a desktop app for customer service teams who connect to customers'
VPSes all day. Type an address, press **Connect**, and you are in. When it does
not work, Remotter shows everything it knows about the failure, so you can tell
the customer what to fix instead of guessing.

It is built on [Remmina](https://gitlab.com/Remmina/Remmina) and FreeRDP 3, made
by [Digitalku](https://digitalku.com).

## Highlights

- 🖥️ **Windows 7 works out of the box.** RDP uses OpenSSL security level 0
  unless a profile says otherwise, so Windows 7 and Windows Server 2008 R2,
  which only speak TLS 1.0, connect without touching a setting.
- 🔍 **Errors you can act on.** A failed or dropped connection opens a full
  report: FreeRDP's error code and what it means, what the server said, the
  security settings that were tried, the FreeRDP log of that attempt, and a
  short list of what to check next. One click copies it; every report is also
  kept in `~/.local/share/remotter/connection-errors.log`.
- ⚡ **Quick connect first.** Protocol, address, **Connect**. The resolution
  you pick stays for the next start.
- 🕘 **History and Saved.** Every quick connection is listed in History; save
  one to Saved when the customer becomes a regular.
- 🔍 **Auto protocol.** Type an address, with or without a port: Remotter
  finds out whether it is RDP or VNC before connecting.
- 🔑 **Default user per protocol.** Set the usual RDP and VNC accounts
  once in Preferences → Login; Quick Connect and History log in with them.
- 🪟 **Windows login screen.** Optionally skip Remotter's login form and log
  in on the server's own Windows login screen instead.
- 🌗 **Follows your desktop.** Dark or light as GNOME is set, a tray icon in the
  top bar, and one menu instead of a wall of toolbar buttons.
- 🔒 **No telemetry.** No statistics, no news feed, no calls home; passwords
  go to the desktop keyring.

## Install

From the Digitalku Flatpak remote, which also delivers updates through GNOME
Software and KDE Discover:

```sh
flatpak install https://flatpak.digitalku.com/com.digitalku.remotter.flatpakref
```

Or click **[Install](https://flatpak.digitalku.com/com.digitalku.remotter.flatpakref)**
to open it in your software centre.

## A closer look

### When a connection fails

<img alt="A connection error report with FreeRDP's error code, hints and log" src="docs/images/error-report.png">

The headline says what happened. *Technical details* holds the rest: the
connection (profile, server, user, resolution, what Auto found), the RDP security
layers and the TLS level used, the FreeRDP error with its name and meaning, the
server's own reason when it ended a session, hints for the common cases
(nothing listening, TLS handshake, wrong password, NLA, licensing), and the
FreeRDP log lines of that attempt. **Copy report** puts all of it on the
clipboard, ready for a ticket or a chat with a colleague.

### History and Saved

<p>
  <img alt="The History tab" src="docs/images/history.png" width="49%">
  <img alt="The Saved tab" src="docs/images/saved.png" width="49%">
</p>

History remembers every quick connection with its protocol, resolution and
time; double-click to connect again, or **Save to Saved…** to make it a
profile. The address field filters both lists as you type.

### Login and default user

<p align="center">
  <img alt="Preferences, Login tab" src="docs/images/login.png" width="620">
</p>

In Preferences → Login: one account per protocol, kept in the desktop keyring
like any saved password. If a server refuses it, Remotter asks for credentials
as usual.

The same tab has **Accept RDP server certificates without asking** (off by
default: turn it on to skip the certificate question, also after a VPS was
reinstalled) and **Enter the RDP login in Remotter** (on by default). Turn it
off to log in on the server's own Windows login screen instead: RDP then
connects without NLA and without Remotter's login form, and the default RDP
user is not used. A server that only allows Network Level Authentication
refuses this, and the error report says so.

## Build from source

Remotter is C, GTK 3 and CMake. On Ubuntu 26.04:

```sh
sudo apt install cmake ninja-build gettext scdoc freerdp3-dev \
  libsodium-dev libjson-glib-dev libsecret-1-dev \
  libsoup-3.0-dev libcurl4-openssl-dev libvncserver-dev \
  libayatana-appindicator3-dev libgcrypt20-dev libgtk-3-dev libxkbfile-dev \
  libcups2-dev libavahi-ui-gtk3-dev libssl-dev libfuse3-dev

cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$PWD/scratch/install"
ninja -C build install
scratch/install/bin/remotter
```

The Flatpak is built with `packaging/flatpak/build-local.sh`.
[CLAUDE.md](CLAUDE.md) and [docs/ai/](docs/ai/) describe the code and every
change made to Remmina.

## Credits and license

Remotter is a fork of [Remmina](https://remmina.org) 1.4.41, by Antenore Gatta,
Giovanni Panozzo, Hiroyuki Tanaka and many other contributors, listed in
[AUTHORS](AUTHORS) and in the About dialog. RDP is
[FreeRDP](https://www.freerdp.com).

GPL-2.0-or-later with the OpenSSL exception, as Remmina: see [COPYING](COPYING)
and [LICENSE.OpenSSL](LICENSE.OpenSSL).
