#!/bin/bash
# Copyright (C) 2026 SylveonDeko
#
# package-tools.sh OUT_TAR  builds enodia-usb and its GUI as an AppImage, with qmake from Qt 6.5 or newer on PATH
set -euo pipefail

out_tar=$(realpath -m "$1")
src=$(realpath tools/enodia-usb)
work=$(realpath -m build/tools)
rm -rf "$work"
mkdir -p "$work/stage/enodia-usb" "$work/dl" "$work/AppDir/usr/bin"

cmake -S "$src" -B "$work/cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build "$work/cmake" -j"$(nproc)"
[ -x "$work/cmake/enodia-usb-gui" ]

for t in linuxdeploy linuxdeploy-plugin-qt; do
	curl -fsSL -o "$work/dl/$t-x86_64.AppImage" "https://github.com/linuxdeploy/$t/releases/download/continuous/$t-x86_64.AppImage"
	chmod +x "$work/dl/$t-x86_64.AppImage"
done

cp "$work/cmake/enodia-usb-gui" "$work/AppDir/usr/bin/"
export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE=$(command -v qmake6 || command -v qmake)
export LDAI_OUTPUT="$work/stage/enodia-usb/Enodia_USB-x86_64.AppImage"
(cd "$work/dl" && PATH="$work/dl:$PATH" ./linuxdeploy-x86_64.AppImage --appdir "$work/AppDir" \
	--desktop-file "$src/enodia-usb.desktop" --icon-file "$src/enodia-usb.png" \
	--plugin qt --output appimage)

cp "$work/cmake/enodia-usb" "$src/70-enodia-usb.rules" "$work/stage/enodia-usb/"
tar -C "$work/stage" -czf "$out_tar" enodia-usb
