# Physical USB on macOS

[README](../README.md) · [Game management](games.md) · [Virtual alternative](virtual.md)

Physical access is experimental. A failed transfer, power loss or an incompatible game can leave Downloads unusable. A backup can help with game files, but it cannot repair firmware or guarantee recovery. Test your package in Virtual first.

## Why Terminal and sudo are required

Finder may show an empty disk such as `NO NAME`. The console uses a small USB mass-storage volume to exchange messages. The Downloads files are accessed through the console’s firmware. **Do not format the volume or drag games onto it.**

Mobi2Dev identifies the USB media using IOKit, reads the raw drive to check the transport, then opens it for read/write access. Even a catalog query sends commands to mailbox sectors and reads the replies. Browsing does not request game installation or deletion. The connector temporarily unmounts the transport volume when needed and attempts to remount it afterward. It can disappear briefly from Finder.

This build ships without a signed privileged helper. There is no in-app administrator prompt. Full Disk Access and Unix access to the raw device are separate checks. Giving the app Full Disk Access alone does not provide root privileges.

## Connect and back up

1. First [open and approve the prebuilt app](../README.md#download-for-macos) or build and test from source as a normal user. Quit any running instance. Close other console managers, connect only the target MobiGo 2 and ensure stable power. Use a USB data cable.
2. In Terminal, launch the trusted executable directly. For the prebuilt app in Applications, use `sudo /Applications/Mobi2Dev.app/Contents/MacOS/mobi2dev`. For a source build, run the command below from the repository root. Enter your administrator password in Terminal if prompted.

   ```sh
   sudo ./build/mobi2dev.app/Contents/MacOS/mobi2dev
   ```

   This elevates the entire GUI. Use only a build and input files you trust. Avoid running Virtual or opening unrelated files in this session. Files created by this instance may be owned by root.
3. Power on the console. Choose **Device → Connection → Physical MobiGo 2 → Initialize connection**. Look for **✓ Connected**, then review the storage totals and the games in **Game browser**. Stop if the values look wrong or the connection is unstable.
4. Return to **Device → Connection → Backup…**. Save the ZIP on your Mac outside the mounted volume. Wait for verification. Keep a second private copy and check that you can access it before changing the console.

The backup includes the active regional Downloads catalog and the MBA files found in that folder, including those absent from the menu. It records the region and file checksums. The app reads back the archive to verify it. **Other regions, firmware, settings and a full flash image are outside this backup’s scope.** Treat the ZIP as private game data.

## Change and disconnect

Follow the [install or delete steps](games.md). Physical installs save a verified recovery ZIP by default. You can skip it for one install if you already have a current backup. If a requested backup fails, the install stops. Deletion, [cleanup of incomplete transfers](games.md#remove-an-incomplete-physical-transfer) and restore always require a new verified ZIP. Check the path in the result.

Keep USB connected until the operation and refresh finish. Do not retry a failed write blindly. Reconnect and compare the current list with the backup first.

Quit Mobi2Dev, eject the remounted volume in Finder and unplug the cable after ejection completes. Power the console off and back on before launching the new game from **My Downloads → Games**. A first launch directly after USB use has produced a black screen on hardware. A restart helped in the reported case. Compatibility with other games and devices remains unverified.

## Restore Downloads

1. Reconnect the same console. Choose **Device → Connection → Restore…** and select a trusted Mobi2Dev ZIP for the same region.
2. Inspect the preview. Restore can change the visible menu and its order. Cancel if the target or expected changes are unclear.
3. Confirm only after checking free space and write access beside the archive. The app writes a verified pre-restore ZIP there, copies missing eligible games, checks their contents and updates the catalog last.
4. Review the refreshed games before ejecting. Extra files can remain on the device even if they disappear from the restored menu. A different file with the same name blocks restore. Named system files such as `MM.MBA` are preserved in backups and treated as read-only during restore.

Physical deletion and restore need further hardware validation. If a catalog is unreadable, a backup cannot be verified or an error persists, preserve the ZIP and stop further writes.

## If initialization fails

- **Raw access denied** — Check that you launched the executable above. If macOS privacy controls still deny access, review the permissions of the launching terminal under **Privacy & Security → Full Disk Access**. Only grant broad access if you understand its scope.
- **Busy volume** — Close applications using the volume and retry after they release it. Avoid forced unmounts.
- **No device or invalid storage totals** — Check power and the cable, reconnect and initialize again. Do not infer free space from Finder’s transport volume.
- **Unavailable connector** — Check that you built on macOS with `MOBI2DEV_WITH_PHYSICAL_USB=ON`.
