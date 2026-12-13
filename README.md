<img src="desktop/assets/app-icon.png" width="100" alt="Mobi2Dev app icon">

# Mobi2Dev

**A macOS-first game manager for VTech MobiGo 2.** Browse **My Downloads → Games**, inspect local MBA packages and install your own games on a physical or emulated console through the same Qt interface.

[Download](#download-for-macos) · [Build on macOS](#build-on-macos) · [Virtual console](docs/virtual.md) · [Physical USB](docs/physical.md) · [Game management](docs/games.md) · [Development](docs/development.md)

> [!IMPORTANT]
> This independent, unofficial project offers source code and an unsigned macOS preview. Supply your own lawfully obtained firmware for Virtual and only use games you have permission to use. Firmware, games and vendor software are excluded. Physical USB is experimental and requires `sudo`. Start with Virtual or a saved index if you want to explore without touching hardware.

## Download for macOS

**[Get the prebuilt Mobi2Dev.app from GitHub Releases](https://github.com/ComradeLV/mobi2dev/releases)** · [0.1.0 release notes](packaging/macos/RELEASE.md)

The macOS ZIP includes the desktop app, compatible Virtual companion, runtime libraries, source and license notices. You can skip the build instructions.

### System requirements

| Component | Requirement for the prebuilt app |
| --- | --- |
| Operating system | macOS 26.0 or later with x86_64 support |
| Processor | Intel Mac or Apple Silicon with Rosetta 2 |
| Storage | Allow 1 GB for extraction and Virtual storage, plus space for backups and games |
| Virtual | Your own lawfully obtained [MobiGo 2 firmware](docs/virtual.md#prepare-a-local-folder) |
| Physical USB | MobiGo 2, data cable, administrator privileges and `sudo` |

1. Download `Mobi2Dev-0.1.0-macOS-x86_64.zip`, extract it and move **Mobi2Dev.app** to **Applications**. Keep the included documentation, licenses and source folder.
2. Open the app once from Finder. **This build is unsigned and has not been notarized by Apple.** Expect a Gatekeeper warning. If macOS blocks launch because it cannot verify the developer, dismiss the warning. Only if you trust the download, go to **System Settings → Privacy & Security**, scroll to **Security**, click **Open Anyway** beside Mobi2Dev and confirm. See [Apple’s guidance](https://support.apple.com/en-us/102445). Stop if macOS reports malware or a damaged app.
3. For local games, saved indexes and Virtual, use the normal launch. **Physical USB requires `sudo`**, even for listing games. Quit the normal instance first. In Terminal run

   ```sh
   sudo /Applications/Mobi2Dev.app/Contents/MacOS/mobi2dev
   ```

   The connector reads the raw drive and sends mailbox commands. There is no signed helper for an in-app password prompt. The entire app runs as root. Quit it when finished.

## As-is and device risk

Mobi2Dev is provided **as is**, without warranty. You use it at your own risk. USB operations and incompatible software can cause data loss, corrupt storage or leave a console unusable. To the fullest extent permitted by applicable law, the authors and copyright holders disclaim liability for device damage, lost data and other harm arising from use of the software. This does not limit rights or remedies that cannot legally be excluded.

Make a verified Downloads backup before changing a physical device. It covers the active region’s game files and catalog only. It cannot restore firmware or guarantee recovery.

See the [MIT license](LICENSE), [companion license](emulator/COPYING) and [component notices](THIRD_PARTY.md) for the applicable terms.

## Choose a workflow

| What you want to do | Where to start | What you need |
| --- | --- | --- |
| Inspect packages on your Mac | **Game Library → Add MBA files…** | Local MBA files. Works offline. |
| Read an existing catalog | **Device → Connection → Saved index** | A local `MBASORT.LST`. Read-only. |
| Test an install and launch it from the stock menu | **Device → Connection → Virtual MobiGo 2** | [Compatible patched emulator](emulator/README.md) and your own firmware folder |
| Browse, back up or change a real console | **Device → Connection → Physical MobiGo 2** | macOS, USB data cable and [privileged launch](docs/physical.md) |

**Game Library** keeps track of files on your computer. **Device → Game browser** shows the selected console. Adding a package to the library leaves the console unchanged.

## Screenshots

### Connect a console

![Mobi2Dev Connection page with Physical MobiGo 2 selected](screenshots/mobi2dev-connection.png)

### Review local games

![Mobi2Dev Game Library showing local packages and game icons](screenshots/mobi2dev-library.png)

## Build on macOS

Install the Xcode Command Line Tools with `xcode-select --install` if needed. With [Homebrew](https://brew.sh/) available, open Terminal in an empty working directory and run the following commands.

```sh
brew install cmake ninja qtbase libarchive
git clone https://github.com/ComradeLV/mobi2dev.git
cd mobi2dev
cmake -S . -B build -G Ninja \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase);$(brew --prefix libarchive)"
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure
open build/mobi2dev.app
```

If using a source ZIP, extract it and start with the CMake command from the folder containing `CMakeLists.txt`. Run builds and tests as your normal user. The desktop and default tests work without a console, emulator or firmware.

### Add Virtual support

The expected emulator is [MaxNiftyNine/MobiGo2Emulator](https://github.com/MaxNiftyNine/MobiGo2Emulator) with Mobi2Dev’s USB patches. A standard upstream executable lacks the control channel used by the desktop. Quit Mobi2Dev and run these commands from the same directory.

```sh
brew install pkgconf sdl2
./emulator/build.sh
open build/mobi2dev.app
```

The script requests only the pinned source files and license, checks their hashes and builds a companion next to the desktop app. An [offline build](emulator/README.md) is also supported.

1. Choose **Virtual MobiGo 2 → Choose firmware…** and select the [local firmware folder](docs/virtual.md#prepare-a-local-folder).
2. Click **Start emulator**, then **Connect USB**. Wait for **Game browser**.
3. Choose **Install game…**, select your MBA, check the target and confirm. Wait for verification.
4. Click **Disconnect USB**. After the emulator restarts, launch the game from **My Downloads → Games**.

The development firmware set came from the local [MobiGo2Emulator](https://github.com/MaxNiftyNine/MobiGo2Emulator) and [MobiGo2StarterProject](https://github.com/MaxNiftyNine/MobiGo2StarterProject) checkouts. These are provenance references. Neither project’s source license grants permission to use or redistribute firmware. See [provenance and notices](THIRD_PARTY.md).

### Connect physical hardware from a source build

> [!WARNING]
> Even listing games requires raw drive reads and sending commands through the console’s USB mailbox. This build has no signed privileged helper and cannot request an administrator password in the app. Quit the normal instance and launch a trusted build from Terminal with `sudo`. The **entire app** runs as root.

```sh
sudo ./build/mobi2dev.app/Contents/MacOS/mobi2dev
```

Choose **Physical MobiGo 2 → Initialize connection**. Check the detected storage and games, then make a **Downloads backup** before changing anything. It covers the regional catalog and game files only. Read the [physical USB guide](docs/physical.md) for permissions, backup scope, recovery and safe disconnection. Quit the privileged instance when finished. Local browsing, saved indexes and Virtual work without `sudo`.

## Platform status

We’re building toward Linux and Windows support. macOS is the current development and test platform.

| Platform | Desktop | Virtual USB | Physical USB |
| --- | --- | --- | --- |
| macOS | Built and tested | Install, read-back and restart tested with a specific firmware set | Experimental. Browsing, backup and installation reported on hardware. Restore and deletion require further hardware testing. |
| Linux | Portability target, unverified | POSIX bridge available, unverified | Backend pending |
| Windows | Portability target, unverified | Windows control channel pending | Backend pending |

## Special thanks

Special kudos to [@MaxNiftyNine](https://github.com/MaxNiftyNine) for the hard work behind [MobiGo2Emulator](https://github.com/MaxNiftyNine/MobiGo2Emulator) and [MobiGo2StarterProject](https://github.com/MaxNiftyNine/MobiGo2StarterProject). These projects laid the technical foundation for Mobi2Dev. The emulator powers our Virtual console and lets us test game installs through the stock MobiGo 2 menu before trying them on real hardware. Thank you for sharing that work with the community!

## Project information

- [Manage games](docs/games.md) covers IDs, conflicts, deletion and recovery.
- [Development and testing](docs/development.md) explains the architecture, build options and private integration tests.
- [Contributing](CONTRIBUTING.md) explains how to report bugs without sharing device data.
- Original desktop code is licensed under [MIT](LICENSE). The emulator companion and patches are [GPL-2.0-or-later](emulator/COPYING). See [third-party notices](THIRD_PARTY.md) for scope and credits.

Mobi2Dev is independent of VTech. Product names identify compatible hardware and software.
