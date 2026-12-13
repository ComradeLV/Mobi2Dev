# Licensing and provenance

## Project components

| Component | Origin and terms |
| --- | --- |
| Original desktop, physical connector, protocol code, desktop tests, root build files and original documentation | Mobi2Dev contributors, [MIT](LICENSE). The desktop incorporates the maintainer’s earlier MobigoLibrary metadata reader, stock-index and volume handling, data model and tests under the same terms. |
| Native companion, patches, bridge and companion build support in `emulator/` | [MaxNiftyNine/MobiGo2Emulator](https://github.com/MaxNiftyNine/MobiGo2Emulator/tree/4c58b656d4724fe50d55248f925a969bd43aa293) and [Mobi2Dev modifications](emulator/README.md#changes-to-the-pinned-source), GPL-2.0-or-later. See the [upstream notice](emulator/UPSTREAM-LICENSE) and [license text](emulator/COPYING). The desktop launches this program separately. |
| App icon and interface screenshots | Supplied by the maintainer for this project. The ICNS is a macOS rendition of the PNG. The library screenshot illustrates packages on a development computer. Game names and artwork shown in context belong to their respective owners. No game files or separate game artwork are distributed. The source licenses do not grant rights to third-party artwork or marks. |

## Firmware provenance

Development used the local firmware sets associated with [MaxNiftyNine/MobiGo2Emulator](https://github.com/MaxNiftyNine/MobiGo2Emulator) at `4c58b656d4724fe50d55248f925a969bd43aa293` and [MaxNiftyNine/MobiGo2StarterProject](https://github.com/MaxNiftyNine/MobiGo2StarterProject) at `31709c8df3c708ca2a8e2d0018c8ec5c931e81c9`. The internal ROM, SPI and assembled NAND matched byte for byte across the two local sets. The Starter Project is a development reference, with no SDK required to build Mobi2Dev.

These references document compatibility and origin. Each user must independently obtain firmware they may lawfully use. Firmware, commercial software, console backups and games are outside this source distribution. VTech and MobiGo are names of their respective owner. No affiliation or endorsement is implied.

## External dependencies

For source builds, install these separately. The prebuilt macOS ZIP includes runtime libraries, their notices and source locations. Check the notices for the versions and build options you use, especially if distributing binaries.

- Desktop — [Qt 6](https://doc.qt.io/qt-6/licensing.html) Core, Gui, Widgets and Concurrent. Qt offers commercial and open-source terms including LGPL and GPL, depending on the component. [libarchive](https://github.com/libarchive/libarchive/blob/master/COPYING) provides ZIP support under BSD-style and individual file terms.
- Companion — [SDL2](https://www.libsdl.org/license.php) uses the zlib license.
- macOS — Foundation, IOKit and the platform build tools come from Apple’s development environment and are subject to its applicable agreements. No platform SDK is bundled.
