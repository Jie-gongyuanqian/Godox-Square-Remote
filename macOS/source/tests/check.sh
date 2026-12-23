#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sh build.sh
swiftc -swift-version 5 -import-objc-header src/Bridge.h src/Wire.swift tests/main.swift build/Bridge.o -framework Carbon -framework IOKit -lz -o build/unit
build/unit
clang -std=c11 -I../../source/main -c tests/virtual.c -o build/virtual.o
swiftc -swift-version 5 -import-objc-header src/Bridge.h src/Wire.swift src/Hub.swift src/Controls.swift tests/Integration.swift build/virtual.o -lz -o build/integration
build/integration
