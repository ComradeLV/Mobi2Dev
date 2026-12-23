# Manage games

[README](../README.md) · [Physical USB precautions](physical.md) · [Virtual consoles](virtual.md)

## Library or browser?

- **Game Library** catalogs local files by path. Add individual MBA files or open a folder. Moving the files can break those references. Re-add them from their new location. There is no online store or automatic download.
- **Device → Game browser** reads the selected console’s regional Downloads menu. Use **Refresh** to read it again. A USB connection is required to change anything.
- **Device → Connection → Saved index → Open index…** reads a local `MBASORT.LST` without connecting. Keep matching MBA files beside it for metadata. If only the index is available, expect less detail. Saved indexes are read-only.

## Install a game

Use only a trusted, authorized package. An MBA contains executable game code. Header checks cannot prove that a game is safe or compatible.

1. Connect the [virtual](virtual.md) or [physical](physical.md) console.
2. In **Game browser**, click **Install game…**. Choose a package from your library or add a file. You can also start in **Game Library** and choose **Connect to install** to keep your selection while connecting.
3. Select **Install…**. Check the title, filename and destination. Cancel if the target is wrong.
4. On physical hardware, **Back up Downloads before installing** is checked by default. It reads all games in the active region and saves a verified recovery ZIP beside the source MBA. This can take several minutes. If you already have a current backup, you can uncheck it for this install only. The next install defaults to a new backup.
5. Click **Install Game** or **Install without backup** and wait for verification. Both paths recheck the catalog and verify the game before adding its menu entry. Existing entries retain their order.
6. Select **View on device**. Follow the disconnection steps for your target before playing from **My Downloads → Games**. Installation leaves the main launcher in place.

### Filenames and duplicate IDs

An installable filename consists of eight decimal digits matching the content ID in the MBA header, followed by `.MBA`. For example, ID `1234567` corresponds to `01234567.MBA`. The example is illustrative. There is no reserved range guaranteed free across devices.

Changing a filename cannot change the internal ID. An identical installed game is recognized. A conflicting filename or ID blocks installation. To publish a distinct game, generate a package with a distinct ID in your own build. For a replacement with the same ID, keep the old package and a backup, then review the deletion risks first. There is no in-place overwrite.

### After an interrupted install

The Games menu and the MBA files can disagree. Mobi2Dev writes the file first, verifies it and updates the menu last. Keep the pre-install ZIP. Once the device connection is stable, refresh the browser and select the original MBA to review the install preview.

- If the unlisted file matches exactly, the confirmation offers to add just the missing menu entry.
- On a physical console, the preview can offer **Remove incomplete file** for a shorter, unlisted file. This requires a complete metadata header and a byte-for-byte match with the beginning of the selected MBA. See the cleanup steps below.
- If the sizes match but the contents differ, the preview shows the first 12 characters of each SHA-256 hash to identify the builds. Mobi2Dev never overwrites a different game.
- If Games lists a missing file, the preview stops. Preserve the backup and investigate before making more changes. Restoring a ZIP does not remove extra files.

#### Remove an incomplete physical transfer

1. Select the same full MBA used for the interrupted install. Wait for the comparison and check the region, filename and sizes. Cancel if anything is unexpected.
2. Choose **Remove incomplete file**. Keep USB connected while Mobi2Dev creates and verifies a mandatory regional Downloads ZIP in your home folder. This takes several minutes. Retain the original pre-install ZIP too. The cleanup ZIP contains the incomplete file and cannot supply a playable copy of it.
3. Mobi2Dev rechecks the device, catalog and file contents, requests deletion once and verifies that the file is gone and the catalog is unchanged. If verification fails or USB disconnects, stop and inspect the device before another write.
4. After **Cleanup complete**, wait for the refresh, then select the full MBA again and confirm a normal installation. Cleanup never starts an install automatically.

## Delete a game

In **Device → Game browser**, select **Delete…**, verify the title, filename and target, then confirm **Delete game**. Cancel is the default. Wait for the list to refresh. The local package and library entry remain on the computer.

Mobi2Dev leaves **Recently Played** history alone. A game can still appear there after removal from **My Downloads → Games**.

Only eligible numbered entries with a matching ID, valid size and header checksum can be removed. The app verifies the revised menu, requests deletion of the selected file and checks the result. If the console refuses and the file is intact, it attempts to restore the previous menu. Recovery can fail.

- **Physical** saves a verified regional Downloads ZIP in the launching user’s home folder before deletion. Record the reported path. See [restore limits](physical.md#restore-downloads).
- **Virtual** keeps one `.nand.before-delete` snapshot. Each deletion replaces the previous snapshot. For rollback, stop the emulator, preserve the current `.nand` elsewhere and copy the matching snapshot over that profile’s `.nand`. This rolls back the entire virtual console, including later changes. Leave the original firmware folder alone.
