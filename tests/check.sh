#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
common() {
    cc -I../source/main -std=c11 -Wall -Wextra -Werror -Wno-unused-variable -fsanitize=address,undefined "$@"
}
for name in core queue factory; do
    common "$name.c" -o "build/$name"
    "build/$name"
done
for variant in 0 1; do
    common -DHEADLESS_USB_ONLY=$variant pipeline.c ../source/main/preview.c -o "build/pipeline-$variant"
    "build/pipeline-$variant"
done
common -DHEADLESS_USB_ONLY=1 ../headless/test.c ../source/main/preview.c -o build/headless
build/headless
