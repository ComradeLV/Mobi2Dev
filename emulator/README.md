# Native Mobi2Dev companion

[Desktop build](../README.md#build-on-macos) · [Virtual guide](../docs/virtual.md) · [Notices](../THIRD_PARTY.md)

The supported Virtual target is [MaxNiftyNine/MobiGo2Emulator at 4c58b65](https://github.com/MaxNiftyNine/MobiGo2Emulator/tree/4c58b656d4724fe50d55248f925a969bd43aa293), built with the patches here. The desktop starts the companion as a separate process and talks to it over private standard input and output pipes. A stock emulator build will not respond to that protocol.

## Build from the repository root

Use a native C++20 compiler, CMake, POSIX shell, patch, curl, shasum or sha256sum, pkg-config, and SDL2. Build under your regular account. On macOS with the Command Line Tools installed, run

```sh
brew install cmake pkgconf sdl2
./emulator/build.sh
```

The script requests the 19 files named in [upstream.sha256](upstream.sha256) from the pinned revision on GitHub. They comprise the upstream CMake file, license and C++ sources. The full upstream repository contains other material including firmware. A full checkout is unnecessary. The script does not fetch firmware, games or a prebuilt emulator.

For an offline build, point the script at an existing local **source-only** directory containing the exact unmodified files in the manifest, with their paths preserved.

```sh
./emulator/build.sh /path/to/reviewed-source
```

A local Git checkout with the pinned commit is also accepted. The script reads only the listed files from that commit and ignores working-tree edits. It verifies all hashes before patching a temporary copy in `build/`. A mismatch stops the build. Verify the input revision and line endings instead of changing the manifest to match unreviewed content.

The macOS executable is `build/mobi2dev Console.app/Contents/MacOS/mobigo2_emu`. The Linux target path is `build/emulator/mobigo2_emu`. Keep the companion with the desktop build and the SDL dependencies installed. These paths are for development builds. The macOS release embeds the companion in `Mobi2Dev.app/Contents/Helpers/`. Virtual chooses firmware [at runtime](../docs/virtual.md).

To run the [handheld input tests](handheld_test.cpp) as part of the build, set
`MOBI2DEV_TEST_FRAME=1` before the build command. The tests use SDL's dummy
video driver and require no firmware. See [the controls guide](../docs/virtual.md#play-with-the-handheld-controls).

## Changes to the pinned source

Mobi2Dev contributors, 2026-12-13 and 2026-12-14. All companion modifications are licensed under GPL-2.0-or-later.

| File | Purpose |
| --- | --- |
| [native-only.patch](native-only.patch) | Removes the MobiGo 1 ROM link dependency and post-build copy. Rejects Emscripten and removes firmware preloads. Uses [companion_launcher.cpp](companion_launcher.cpp) to omit the standalone launcher and its SDL_ttf dependency. Launch from Mobi2Dev. |
| [live-usb.patch](live-usb.patch) | Integrates the desktop control channel, profile handling and isolated installation retry into the native process. |
| [nand-program-address.patch](nand-program-address.patch) | Restricts the stitched NAND addressing fallback to reads so programming uses the selected page. |
| [downloads-transfer.patch](downloads-transfer.patch) | Adjusts Downloads transfers and read-back verification in the emulated USB host. |
| [handheld.patch](handheld.patch) and [handheld.hpp](handheld.hpp) | Draw the native SDL frame, map touch and keyboard input, and keep the window available for power on. |
| [usb_bridge.hpp](usb_bridge.hpp) and [install_session.hpp](install_session.hpp) | Provide the POSIX bridge and recovery session. |

See the [upstream notice](UPSTREAM-LICENSE) and [GNU GPL version 2](COPYING). Preserve the notices and dates when modifying these files.
