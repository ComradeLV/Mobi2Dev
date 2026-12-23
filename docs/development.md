# Development and testing

[Build the desktop](../README.md#build-on-macos) · [Build the companion](../emulator/README.md) · [Contributing](../CONTRIBUTING.md)

## Architecture

| Path | Responsibility |
| --- | --- |
| [desktop](../desktop/) | Qt UI, local library, MBA metadata, index parser, backup archive, shared USB mailbox client and virtual process lifecycle |
| [physical](../physical/) | Native connector interface, macOS IOKit discovery and raw disk sessions, fallback for unsupported platforms |
| [protocol](../protocol/) | Storage response checks and limits on permitted physical Downloads operations |
| [emulator](../emulator/) | Pinned upstream manifest, source patches, companion bridge and native build script |
| [tests](../tests/) | Generated fixtures, fake connector, offscreen UI and optional live virtual USB tests |

The desktop uses CMake 3.21+, C++17, Qt 6 Widgets and Concurrent, and libarchive. macOS physical access also needs Objective-C++, Foundation and IOKit. The companion uses C++20 and SDL separately. Keep the compiler, Qt, libarchive and SDL installations on the same architecture. On macOS, check `brew --prefix` if CMake picks up an unexpected installation.

## Build options

The [normal build](../README.md#build-on-macos) selects the physical connector automatically on macOS. To exercise the fallback without hardware, use a separate build directory.

```sh
cmake -S . -B build-portable -G Ninja \
  -DMOBI2DEV_WITH_PHYSICAL_USB=OFF \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase);$(brew --prefix libarchive)"
cmake --build build-portable --parallel 3
ctest --test-dir build-portable --output-on-failure
```

The prefix example uses Homebrew. On other platforms use local CMake package paths. Linux and Windows remain unverified. Only the macOS transport is implemented for physical devices. A new connector should implement [connector.h](../physical/connector.h) and reuse the mailbox and access checks.

The macOS executable accepts an optional saved index and two path overrides. Use absolute paths and a trusted companion. These commands illustrate separate invocations.

```sh
app=./build/mobi2dev.app/Contents/MacOS/mobi2dev
"$app" --help
"$app" /path/to/MBASORT.LST
"$app" --firmware /path/to/private-folder \
  --emulator "$PWD/build/mobi2dev Console.app/Contents/MacOS/mobigo2_emu"
```

## Default tests

Run `ctest --test-dir build --output-on-failure` after each change. In a fresh build the default tests use no firmware, hardware, network or administrator access.

| Test | Checks |
| --- | --- |
| `library_flow` | Offscreen Qt navigation, install, cancellation, deletion and saved index behavior with a fake connector |
| `physical_install` (macOS) | Backup defaults, one-time opt-out, device identity and permitted write paths using a simulated disk session |
| `stockindex` | Catalog parsing and metadata from temporary synthetic files |
| `storage_info` | Storage mailbox response validation |
| `missing_firmware` | An empty folder fails before starting a companion |
| `downloadbackup` | Archive round-trip and invalid input handling |
| `install_preview` | Simulated USB reads for missing, incomplete, different and identical unlisted files |

## Optional private tests

Use disposable private fixtures only. The stock test expects the specific two-game set with Hangman and Food Fun in that order. A different valid catalog can fail this test. Never place these inputs in the checkout or CI. These examples assume a macOS desktop and companion already built in `build/`.

```sh
emu="$PWD/build/mobi2dev Console.app/Contents/MacOS/mobigo2_emu"
fw=/path/to/private-firmware
./build/virtual_usb_test "$emu" "$fw"
```

This connects USB twice, checking storage, titles and icons. To exercise a persistent installation, supply a compatible, authorized MBA with an unused ID and a new private profile directory.

```sh
profile="$(mktemp -d)"
./build/virtual_usb_test "$emu" "$fw" --install-test /path/to/01234567.MBA "$profile"
```

The test verifies the new catalog after restart, existing entries and duplicate handling. Keep the profile private. For a play test, follow the [stock menu workflow](virtual.md#connect-install-and-play) in a separate disposable user profile. Direct MBA loading does not exercise USB persistence.

To register the live test in CTest, configure a separate build with `-DMOBI2DEV_TEST_FIRMWARE="$fw"` and `-DMOBI2DEV_TEST_EMULATOR="$emu"`. Adding `-DMOBI2DEV_TEST_RESTORE_NAND=/path/to/disposable-copy` enables deletion and restore coverage. Use only a **writable throwaway copy** of a matching NAND. These inputs remain in the local CMake cache until cleared.
