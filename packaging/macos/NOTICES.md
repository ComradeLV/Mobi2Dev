# Mobi2Dev 0.1.0 · License notices

The application is provided as is. The applicable terms and warranty limitations are in the individual license files. No additional EULA applies. Product names and third-party marks belong to their owners.

## Application and source

- Desktop — Copyright © 2026 Mobi2Dev contributors. MIT. See `MIT-Mobi2Dev.txt`.
- Embedded emulator — MaxNiftyNine/MobiGo2Emulator and Mobi2Dev contributors, GPL-2.0-or-later. See `Emulator-notice.txt` and `GPL-2.0.txt`. The modified companion runs in its own process. `Source/Emulator` includes the pinned source inputs. `Source/mobi2dev/emulator` contains the dated changes, bridge and build script.
- The app icon and screenshots are supplied by the maintainer. Images of game tiles illustrate the interface. No license to third-party art, firmware or games is granted. See `Source/mobi2dev/THIRD_PARTY.md`.

## Runtime libraries

See `components.txt` for the installed versions and `Source/Homebrew/SOURCES.md` for corresponding sources, patches and checksums. The Homebrew build recipes are included under the BSD 2-Clause terms in `Homebrew.txt`. Platform libraries from macOS remain part of the host system.

- Qt Base 6.10.1 — Copyright © The Qt Company Ltd. and other contributors. Qt Core, Gui, Widgets, Concurrent, DBus and the Cocoa and offscreen plugins are used under LGPL-3.0. The Qt SPDX inventory includes third-party notices and also lists modules outside this bundle.
- GLib and GThread — The GLib authors. GNU libintl — Copyright © 1995–2025 Free Software Foundation, Inc. Graphite2 — Copyright © 2010 SIL International. These libraries offer LGPL-2.1-or-later and are distributed here under LGPL-3.0. See `LGPL-3.0.txt` and `GPL-3.0.txt`.
- libdbus — D-Bus contributors, GPL-2.0-or-later, distributed here under GPL-3.0. See `dbus-COPYING`, `dbus-AUTHORS` and `GPL-3.0.txt`.
- SDL2 — zlib license. libarchive and double-conversion — BSD-style terms. LZ4 library — BSD 2-Clause. Zstandard — BSD. liblzma — 0BSD. libb2 — CC0.
- Portions of this software are copyright © 1996–2025 The FreeType Project (https://freetype.org/). All rights reserved. FreeType is used under the FreeType License. HarfBuzz, libpng, ICU, MD4C and PCRE2 have their own notices and terms included here.

The libraries are dynamically linked. You may replace the LGPL libraries with interface-compatible modified versions and reverse engineer the application to debug those modifications. No license term here restricts rights granted by the component licenses. Build instructions and library replacement details are in `Source/mobi2dev/packaging/macos/README.md`.
