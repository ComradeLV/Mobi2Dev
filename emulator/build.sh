#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu

platform=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
revision=4c58b656d4724fe50d55248f925a969bd43aa293
support="$platform/emulator"
if [ "$#" -gt 1 ]; then
    echo "Usage: $0 [local-upstream-source-directory]" >&2
    exit 2
fi
upstream=
if [ "$#" -eq 1 ]; then
    upstream=$(CDPATH= cd -- "$1" && pwd)
fi

# Use a fresh directory so an old source tree cannot contribute files or links.
mkdir -p "$platform/build"
work=$(mktemp -d "$platform/build/companion.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
source="$work/source"
mkdir -p "$source/src"
while read -r digest name; do
    case "$name" in
        CMakeLists.txt|LICENSE|src/*.hpp|src/*.cpp) ;;
        *) echo "Unexpected upstream path: $name" >&2; exit 1 ;;
    esac
    case "$name" in *..*|src/*/*) exit 1 ;; esac
    if [ -z "$upstream" ]; then
        curl --fail --silent --show-error --retry 2 --proto '=https' \
          "https://raw.githubusercontent.com/MaxNiftyNine/MobiGo2Emulator/$revision/$name" \
          -o "$source/$name"
    elif [ -e "$upstream/.git" ]; then
        git -C "$upstream" show "$revision:$name" > "$source/$name"
    else
        cp "$upstream/$name" "$source/$name"
    fi
done < "$support/upstream.sha256"
(
    cd "$source"
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 -c "$support/upstream.sha256"
    else
        sha256sum -c "$support/upstream.sha256"
    fi
)
for change in native-only live-usb nand-program-address downloads-transfer; do
    patch -s -d "$source" -p1 < "$support/$change.patch"
done
for file in CMakeLists.txt src/main.cpp src/devices.hpp src/usb_panel.hpp; do
    prefix='//'
    if [ "$file" = CMakeLists.txt ]; then prefix='#'; fi
    echo "$prefix Modified by Mobi2Dev contributors on 2026-12-13 for native virtual USB support." > "$work/marked"
    cat "$source/$file" >> "$work/marked"
    mv "$work/marked" "$source/$file"
done
cp "$support/companion_launcher.cpp" "$support/usb_bridge.hpp" "$support/install_session.hpp" "$source/src/"
cmake -S "$source" -B "$work/native" -DBUILD_TESTING=OFF
cmake --build "$work/native" --parallel 3

if [ "$(uname -s)" = Darwin ]; then
    bundle="$platform/build/mobi2dev Console.app/Contents"
    output="$bundle/MacOS"
    mkdir -p "$output"
    cp "$support/Info.plist" "$bundle/"
else
    output="$platform/build/emulator"
    mkdir -p "$output"
fi
cp "$work/native/mobigo2_emu" "$output/"
