#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-sign-compare \
 -fsanitize=address,undefined -fno-sanitize-recover=all -DHEADLESS_USB_ONLY=1 \
 -Ivendor -Imain tests/engine.c vendor/txv1/tx_core.c -lm -o "$out/check"
"$out/check" > "$out/result"
grep -v '^{' "$out/result"
python3 -B tests/wire.py "$out/result"
if [ "$(uname -s)" = Darwin ] && command -v swift >/dev/null; then
    swift tests/wire.swift
fi
# Compile the production gate logic verbatim with hardware-only callbacks stubbed.
sed -n '/^static atomic_uint window_end;/,$p' main/pairing.h > "$out/gate_under_test.h"
${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Wno-unused-parameter \
 -fsanitize=address,undefined -fno-sanitize-recover=all \
 -I"$out" tests/pair_window.c -o "$out/gate"
"$out/gate" > "$out/timing"
grep '^PASS' "$out/timing"
