#!/bin/bash
# Copyright (C) 2026 SylveonDeko
#
# package.sh HEKATE_ZIP OUT_ZIP  packs output/ into a release zip, with the shared files from the hekate release
set -euo pipefail

hekate_zip=$1
out_zip=$(realpath -m "$2")
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT

unzip -q "$hekate_zip" -d "$stage/hekate"
root=$stage/zip
mkdir -p "$root/bootloader/enodia" "$root/bootloader/ini" "$root/bootloader/payloads" "$root/bootloader/res" "$root/bootloader/sys"

cp output/enodia.bin "$root/"
cp output/enodia.bin "$root/bootloader/enodia/update.bin"
cp output/nyx.bin output/libsys_bt.bso output/libsys_bt64.bso output/libsys_lp0.bso output/libsys_minerva.bso "$root/bootloader/enodia/"
cp "$stage"/hekate/bootloader/res/icon_*.bmp "$root/bootloader/res/"
cp -r "$stage"/hekate/bootloader/sys/l4t "$root/bootloader/sys/"
cp "$stage"/hekate/bootloader/sys/emummc.kipm "$stage"/hekate/bootloader/sys/thk.bin "$root/bootloader/sys/"

rm -f "$out_zip"
(cd "$root" && zip -qr "$out_zip" .)
