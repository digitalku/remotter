# Remotter

A remote desktop client for checking customers' servers, made by Digitalku.
Remotter is a fork of [Remmina](https://gitlab.com/Remmina/Remmina) 1.4.41
and connects over **RDP, VNC and SSH**.

## What is different from Remmina

- **Windows 7 works out of the box.** RDP uses OpenSSL security level 0 unless
  a profile sets another level, so Windows 7 and Windows Server 2008 R2, which
  only speak TLS 1.0, connect without changing anything.
- **Full error reports.** When a connection fails or drops, Remotter shows
  everything it knows: FreeRDP's error code and its meaning, what the server
  said, the security settings that were tried, the FreeRDP log of that attempt,
  the connection details and what to check next. One click copies the report,
  and every report is also kept in `~/.local/share/remotter/connection-errors.log`.
- **Resolution under Quick Connect.** Choose the remote desktop size next to
  the address bar; Remotter remembers it for the next start.
- RDP, VNC and SSH only, English only, and nothing is sent to remmina.org.

Remotter keeps its own settings and profiles (`~/.config/remotter`,
`~/.local/share/remotter`) and runs beside an installed Remmina.

## Installing

From the Digitalku Flatpak remote:

```sh
flatpak install https://flatpak.digitalku.com/com.digitalku.remotter.flatpakref
```

## Building

See [CLAUDE.md](CLAUDE.md#building-and-running-locally-ubuntu-2604) for the
packages and commands on Ubuntu 26.04.

## License

GPL-2.0-or-later with the OpenSSL exception, as Remmina. See
[COPYING](COPYING) and [LICENSE.OpenSSL](LICENSE.OpenSSL). Remmina's authors
are credited in [AUTHORS](AUTHORS) and in the About dialog.
