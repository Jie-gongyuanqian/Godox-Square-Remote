#!/bin/sh
# Run in the IDF 6.2 environment after both firmware builds and the app build.
set -eu
cd "$(dirname "$0")/.."
target="$PWD/dist/assets"
mkdir -p "$target"
pack() {
    board=$1
    dir=$2
    app=$3
    size=$4
    (
        cd "$dir"
        grep -q -- "--flash-size $size" flash_args
        grep -qx "0x10000 $app" flash_args
        grep -qx '0x0 bootloader/bootloader.bin' flash_args
        grep -qx '0x8000 partition_table/partition-table.bin' flash_args
        # Only the factory image spans NVS. Preserve the original image headers.
        python -m esptool --chip esp32s3 merge-bin -o "$target/$board-factory-0x0.bin" \
            0x0 bootloader/bootloader.bin 0x8000 partition_table/partition-table.bin 0x10000 "$app"
        cp "$app" "$target/$board-app-0x10000.bin"
    )
}
pack Touch-16MB "${TOUCH_BUILD:-source/build}" sr_txinit_probe.bin 16MB
pack SuperMini-4MB headless/build square_usb.bin 4MB
app="macOS/source/build/Square Light.app"
codesign --verify --deep --strict "$app"
ditto -c -k --norsrc --noextattr --noqtn --keepParent "$app" "$target/Square-Light.zip"
cd "$target"
shasum -a 256 SuperMini-4MB-*.bin Touch-16MB-*.bin Square-Light.zip >SHA256SUMS
shasum -a 256 -c SHA256SUMS
