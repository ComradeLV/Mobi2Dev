# Build the unsigned macOS preview

This packaging recipe targets the reviewed Intel Homebrew dependency set for 0.1.0. The Qt app and emulator are separate executables in one relocatable bundle. The helper accepts launch arguments from Mobi2Dev. Its standalone launcher is omitted.

## Rebuild from the release ZIP

From the extracted `Source/mobi2dev` folder, install the [desktop prerequisites](../../README.md#build-on-macos) and SDL2. Use a toolchain and Homebrew prefix with matching architectures. For the shipped Intel build use an x86_64 shell, tools and libraries. Source-only checkout users can omit `../Emulator` to retrieve only the pinned source manifest.

```sh
export MACOSX_DEPLOYMENT_TARGET=26.0
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase);$(brew --prefix libarchive)"
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure
./emulator/build.sh ../Emulator
python3 packaging/macos/bundle.py build build/preview "$(brew --prefix)"
```

Use a fresh output directory and Python 3.9+. Run the app from `build/preview/Mobi2Dev.app`. Its library references are relative to the loading file. To use a modified LGPL library, build the matching architecture and ABI, then replace the corresponding file in `Contents/Frameworks` or `Contents/PlugIns` in a private copy. Keep the framework directory structure, install names and relative dependency paths. You may instead rebuild against the modified installation and repeat the bundling step.

## Distribution checks

The license collector is specific to the release builder. It reads notices from the exact Homebrew kegs including local copies of standard license texts in FFmpeg and qtgrpc. These two packages are not linked to the app. Review upstream terms and any changed dependencies before using this script for another build.

1. From the repository root run `python3 packaging/macos/notices.py build/preview "$(brew --prefix)"`. Check each notice and source reference against the packages used. If a third-party source location changes, maintain equivalent access to the exact corresponding source while distributing the binary.
2. Export the reviewed project tree under `Source/mobi2dev`. Include all verified, unmodified manifest inputs at `Source/Emulator`. Exclude all firmware, game packages, local state and build folders. Verify the source path given above works.
3. Preserve the internal framework symlinks when creating the ZIP. Inspect the extracted app with `otool -L` and test it from a different folder. Keep the hash and release notes beside the ZIP. Attach the ZIP to the matching GitHub Release only after review. Do not commit generated artifacts.
