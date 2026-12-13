# Manage games

[README](../README.md) · [Physical USB precautions](physical.md) · [Virtual consoles](virtual.md)

## Library or browser?

- **Game Library** catalogs local files by path. Add individual MBA files or open a folder. Moving the files can break those references. Re-add them from their new location. There is no online store or automatic download.
- **Device → Game browser** reads the selected console’s regional Downloads menu. Use **Refresh** to read it again. A USB connection is required to change anything.
- **Device → Connection → Saved index → Open index…** reads a local `MBASORT.LST` without connecting. Keep matching MBA files beside it for metadata. If only the index is available, expect less detail. Saved indexes are read-only.

## Install a game

Use only a trusted, authorized package. An MBA contains executable game code. Header checks cannot prove that a game is safe or compatible.

1. Connect the [virtual](virtual.md) or [physical](physical.md) console. For hardware, make a verified backup first.
2. In **Game browser**, click **Install game…**. Choose a package from your library or add a file. You can also start in **Game Library** and choose **Connect to install** to keep your selection while connecting.
3. Select **Install…**. Check the title, filename and destination. Cancel if the target is wrong. On hardware, leave enough space and write permission for a recovery ZIP beside the source MBA.
4. Click **Install Game** and wait for verification. The game is copied and checked before its entry is appended to the menu. Existing entries retain their order.
5. Select **View on device**. Follow the disconnection steps for your target before playing from **My Downloads → Games**. Installation leaves the main launcher in place.

### Filenames and duplicate IDs

An installable filename consists of eight decimal digits matching the content ID in the MBA header, followed by `.MBA`. For example, ID `1234567` corresponds to `01234567.MBA`. The example is illustrative. There is no reserved range guaranteed free across devices.

Changing a filename cannot change the internal ID. An identical installed game is recognized. A conflicting filename or ID blocks installation. To publish a distinct game, generate a package with a distinct ID in your own build. For a replacement with the same ID, keep the old package and a backup, then review the deletion risks first. There is no in-place overwrite.

## Delete a game

In **Device → Game browser**, select **Delete…**, verify the title, filename and target, then confirm **Delete game**. Cancel is the default. Wait for the list to refresh. The local package and library entry remain on the computer.

Only eligible numbered entries with a matching ID, valid size and header checksum can be removed. The app verifies the revised menu, requests deletion of the selected file and checks the result. If the console refuses and the file is intact, it attempts to restore the previous menu. Recovery can fail.

- **Physical** saves a verified regional Downloads ZIP in the launching user’s home folder before deletion. Record the reported path. See [restore limits](physical.md#restore-downloads).
- **Virtual** keeps one `.nand.before-delete` snapshot. Each deletion replaces the previous snapshot. For rollback, stop the emulator, preserve the current `.nand` elsewhere and copy the matching snapshot over that profile’s `.nand`. This rolls back the entire virtual console, including later changes. Leave the original firmware folder alone.
