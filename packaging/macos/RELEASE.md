# Mobi2Dev 0.1.0 for macOS

**Unsigned preview · Gatekeeper approval may be required · Physical USB requires `sudo`**

Browse local MBA packages, manage **My Downloads → Games** and try an install in the included Virtual console. The ZIP includes one app with its emulator companion, runtime libraries, source, notices and setup guides. Firmware, games and vendor software are excluded.

## System requirements

- macOS 26.0 or later with support for x86_64 apps. Intel build. Apple Silicon requires Rosetta 2. There is no native arm64 slice.
- Allow at least 1 GB of free space for extraction and Virtual storage, plus space for your own backups and games. No Homebrew, compiler or separate Qt installation is required.
- Virtual requires your own lawfully obtained MobiGo 2 firmware set. Physical access requires a MobiGo 2, a USB data cable and administrator privileges.

## Installation and permissions

1. Download `Mobi2Dev-0.1.0-macOS-x86_64.zip`, extract it and move **Mobi2Dev.app** to **Applications**. Keep the included documentation, licenses and source folder.
2. Open the app once from Finder. **This build is unsigned and has not been notarized by Apple.** Expect a Gatekeeper warning. If macOS blocks launch because it cannot verify the developer, dismiss the warning. Only if you trust the download, go to **System Settings → Privacy & Security**, scroll to **Security**, click **Open Anyway** beside Mobi2Dev and confirm. See [Apple’s guidance](https://support.apple.com/en-us/102445). Stop if macOS reports malware or a damaged app.
3. For local games, saved indexes and Virtual, use the normal launch. **Physical USB requires `sudo`**, even for listing games. Quit the normal instance first. In Terminal run

   ```sh
   sudo /Applications/Mobi2Dev.app/Contents/MacOS/mobi2dev
   ```

   The connector reads the raw drive and sends mailbox commands. There is no signed helper for an in-app password prompt. The entire app runs as root. Quit it when finished.

## Quick start

- **Game Library → Add MBA files…** catalogs authorized games on your Mac.
- **Device → Connection → Virtual MobiGo 2** starts the embedded companion. Choose the folder containing `internalrom.bin`, `spi.bin` and an assembled `nand.bin` or `nand.us-stitched.bin`. Select **Start emulator → Connect USB**. After a verified install, choose **Disconnect USB** and launch the game from **My Downloads → Games**.
- **Device → Connection → Physical MobiGo 2 → Initialize connection** opens your device. Check the game list and storage, then make a verified backup before installing or deleting anything. Never copy files to the empty USB volume in Finder.

Read the guides in `Source/mobi2dev/docs/` before changing real hardware. Physical restore and deletion still need hardware testing. Virtual transfers can time out and trigger one automatic restart and retry. Wait for the result. For a first launch on hardware, wait for refresh, quit the manager, eject the volume, unplug the cable and power cycle the console.

## As-is and device risk

Mobi2Dev is provided **as is**, without warranty. You use it at your own risk. USB operations and incompatible software can cause data loss, corrupt storage or leave a console unusable. To the fullest extent permitted by applicable law, the authors and copyright holders disclaim liability for device damage, lost data and other harm arising from use of the software. This does not limit rights or remedies that cannot legally be excluded.

Make a verified Downloads backup before changing a physical device. It covers the active region’s game files and catalog only. It cannot restore firmware or guarantee recovery.

## Licenses and source

The original desktop code uses MIT. The companion uses GPL-2.0-or-later. See `LICENSES/` and `Source/` in the ZIP for the license texts, corresponding companion sources, build scripts and library source locations. Mobi2Dev is independent of VTech.
