# Use a virtual MobiGo 2

[README](../README.md) · [Build the companion](../emulator/README.md) · [Manage games](games.md)

Virtual runs a separate, playable emulator. The manager sends USB transfers through the emulated controller and reads the guest’s Downloads catalog. An install changes the saved virtual console, so you can test the stock launcher without connecting hardware.

## Prepare a local folder

The [macOS release](../README.md#download-for-macos) includes the companion. For a source build, [build the compatible companion](../emulator/README.md) first. Use a matching MobiGo 2 set that you have lawfully obtained and are allowed to use. Keep the folder private, outside your checkout and build directories. Mobi2Dev provides no firmware downloader.

| File in the selected folder | Required bytes |
| --- | ---: |
| `internalrom.bin` | 131,072 |
| `spi.bin` | 2,097,152 |
| `nand.us-stitched.bin` or `nand.bin` | 138,412,032 |

Use a complete, assembled NAND. Split files alone will fail validation. If both names exist the app selects `nand.us-stitched.bin` first. Matching filenames and lengths cannot establish that the images are compatible. Testing used [one known set](../THIRD_PARTY.md#firmware-provenance). Treat other regions and revisions as unverified.

## Connect, install and play

1. Launch Mobi2Dev from Applications as your normal user. For a source build, run `open build/mobi2dev.app`. Under **Device → Connection**, select **Virtual MobiGo 2**.
2. Choose **Choose firmware…**, navigate into the folder and click **Use this folder**. Select the folder itself, even if individual files look disabled.
3. Click **Start emulator**. A separate console window opens. Select **Connect USB** in Mobi2Dev and wait through boot. The guest should show its PC connection screen. **Game browser** lists the current console’s games in menu order.
4. Choose **Install game…**, select an [install-ready package](games.md), review the target and confirm. Keep the emulator running until Mobi2Dev reports the result. Select **View on device** to check the list.
5. Click **Disconnect USB**. After an install, the emulator restarts from saved storage. A browsing-only session normally detaches without a restart.
6. In the console window open **My Downloads → Games** and select the tile. The game appears in Downloads only. To check persistence, stop and start the emulator again with the same input set.

## Play with the handheld controls

Click the screen to tap it. Use the blue frame around the display for the console buttons. You can also use your keyboard.

| Frame control | Keyboard | Action |
| --- | --- | --- |
| Direction pad and yellow checkmark | Arrow keys and left Ctrl | Move and select |
| Exit and Help | Esc and F1 | Send the game its Exit or Help button |
| Volume − and + | F7 and F8 | Adjust the guest volume |
| Sun | F6 | Send the brightness button |
| Green power button | F2 | Request power off, then press again to boot |
| QWERTY | Tab | Show or hide the keyboard drawer |

You can type directly with the drawer closed. The **DE Y/Z** setting compensates for the Y and Z positions on the tested German firmware. Click it to switch to **US Y/Z** for firmware with the standard QWERTY positions.

Powering off leaves the companion window open. The power button shows **USB** and stays disabled while the virtual cable is connected or a transfer is pending. Disconnect USB before playing. To use the plain display, start Mobi2Dev with `MOBI2DEV_FRAME=0` in its environment.

## Where changes go

The desktop creates a writable copy keyed by the SHA-256 digest of the original NAND. On macOS, the normal location is

```text
~/Library/Application Support/mobi2dev/virtual-consoles/
```

- `<digest>.nand` holds the console's saved state on flash. Moving the original to another folder keeps the same profile if the bytes match. Changing the NAND content selects a different profile.
- For one recognized stitched image, the app adjusts flash allocation metadata in the initial copy and checks the resulting digest. The source remains untouched.
- A lock prevents two sessions from modifying the same profile. Stop the emulator before copying or restoring a profile. Preserve a private copy before experiments. Allow room for the 132 MiB profile and additional temporary copies.
- `<digest>.nand.before-delete` is a single rollback snapshot. See [deletion recovery](games.md#delete-a-game).
- `<digest>.nand.usb.log` holds up to 64 KiB of session events. It may include paths, game names and error text. Remove personal data before sharing excerpts.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Companion missing | For the release, extract the complete app again. For a source build, keep both app bundles together in `build/`. Check [custom paths](development.md). |
| Firmware rejected | Check all three file sizes, permissions and the preferred NAND name. The folder picker expects a directory. |
| Connected but cannot play | Choose **Disconnect USB** to leave PC mode. |
| Window closes during upload | Check Mobi2Dev for **Recovering…**. On a transfer timeout it may close the window intentionally and retry once in a separate process from the last saved NAND. Wait for the result. A successful retry reopens the console. |
| Retry fails or the window stays closed | Keep the profile and log. Restart with the same inputs, reconnect and refresh the catalog before retrying. Do not assume that a missing window means success. |
| Game disappeared after restart | Confirm the NAND digest, macOS account and profile. An elevated launch can use different settings and storage. |
