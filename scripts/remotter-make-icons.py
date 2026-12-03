#!/usr/bin/env python3
"""Make Remotter's icons from the owner's logo kit.

    python3 scripts/remotter-make-icons.py [path/to/remotter-logo-kit]

Writes, in data/desktop/:
  <N>x<N>/apps/com.digitalku.remotter.png   for N = 16 … 512
  scalable/apps/com.digitalku.remotter.svg
      both from "01 Symbol/remotter-symbol-color.svg": the monitor alone, no
      tile behind it (the owner's choice, 2026-12-03). The symbol's own
      viewBox already leaves a margin around it.
  scalable/apps/com.digitalku.remotter-symbolic.svg   "01 Symbol/remotter-symbol-black.svg"
  <N>x<N>/status/com.digitalku.remotter-status.svg    "01 Symbol/remotter-symbol-white.svg" (tray)

Rendering goes through librsvg (GdkPixbuf), the same library GTK uses.
"""

import glob
import os
import re
import sys

import gi

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KIT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, "remotter-logo-kit")
DESKTOP = os.path.join(ROOT, "data", "desktop")

APP_SVG = os.path.join(KIT, "01 Symbol", "remotter-symbol-color.svg")
SYMBOL_BLACK = os.path.join(KIT, "01 Symbol", "remotter-symbol-black.svg")
SYMBOL_WHITE = os.path.join(KIT, "01 Symbol", "remotter-symbol-white.svg")

SIZES = [16, 22, 24, 32, 48, 64, 72, 96, 128, 256, 512]


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def render(svg_path, size, out_path):
    pb = GdkPixbuf.Pixbuf.new_from_file_at_size(svg_path, size, size)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    pb.savev(out_path, "png", [], [])


def sized(svg, size):
    """A one-colour symbol from the kit, with a pixel size for its slot."""
    return re.sub(r'viewBox="20\.00 20\.00 200\.00 200\.00"',
                  f'width="{size}" height="{size}" viewBox="20 20 200 200"', svg.strip(), count=1) + "\n"


def main():
    for path in (APP_SVG, SYMBOL_BLACK, SYMBOL_WHITE):
        if not os.path.isfile(path):
            sys.exit(f"remotter-make-icons: missing {path}")

    scalable = os.path.join(DESKTOP, "scalable", "apps", "com.digitalku.remotter.svg")
    write(scalable, '<?xml version="1.0" encoding="UTF-8"?>\n'
                    '<!-- Remotter app icon: remotter-logo-kit/01 Symbol/remotter-symbol-color.svg '
                    '(scripts/remotter-make-icons.py) -->\n' + sized(read(APP_SVG), 1024))

    for size in SIZES:
        out = os.path.join(DESKTOP, f"{size}x{size}", "apps", "com.digitalku.remotter.png")
        render(scalable, size, out)

    write(os.path.join(DESKTOP, "scalable", "apps", "com.digitalku.remotter-symbolic.svg"),
          '<?xml version="1.0" encoding="UTF-8"?>\n'
          '<!-- Remotter symbolic icon: remotter-logo-kit/01 Symbol/remotter-symbol-black.svg -->\n'
          + sized(read(SYMBOL_BLACK), 16))

    for path in glob.glob(os.path.join(DESKTOP, "*", "status", "com.digitalku.remotter-status.svg")):
        size = int(os.path.basename(os.path.dirname(os.path.dirname(path))).split("x")[0])
        write(path, '<?xml version="1.0" encoding="UTF-8"?>\n'
                    '<!-- Remotter tray icon: remotter-logo-kit/01 Symbol/remotter-symbol-white.svg -->\n'
                    + sized(read(SYMBOL_WHITE), size))

    print(f"Icons written from {KIT}")


if __name__ == "__main__":
    main()
