#!/bin/bash
# Copyright (C) 2026 SylveonDeko
#
# package.sh HEKATE_ZIP OUT_ZIP  packs output/ into a release zip, with the shared files from the hekate release
set -euo pipefail

bt_patch_url=https://gitlab.com/switchroot/android/nx-firmware/-/raw/b8cb28fc24fcc30d337350c76eaf20005ebd92ae/CYW4356A3_001.004.009.0092.0095.bin
bt_patch_sha256=891c36e8bbfa99c50e9653adfd2ce289639d6ebc08af60cdc5401d8eba5085ea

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
curl -fsSL -o "$root/bootloader/enodia/bcm4356.hcd" "$bt_patch_url"
echo "$bt_patch_sha256  $root/bootloader/enodia/bcm4356.hcd" | sha256sum -c --quiet
cp "$stage"/hekate/bootloader/res/icon_*.bmp "$root/bootloader/res/"
cp -r "$stage"/hekate/bootloader/sys/l4t "$root/bootloader/sys/"
cp "$stage"/hekate/bootloader/sys/emummc.kipm "$stage"/hekate/bootloader/sys/thk.bin "$root/bootloader/sys/"

rm -f "$out_zip"
(cd "$root" && zip -qr "$out_zip" .)
