#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="build/Square Light.app/Contents"
mkdir -p "$app/MacOS" "$app/Resources"
cp Info.plist "$app"
export MACOSX_DEPLOYMENT_TARGET=14.0
clang -O2 -Wall -c src/Bridge.c -o build/Bridge.o
swiftc -swift-version 5 -target arm64-apple-macosx14.0 -import-objc-header src/Bridge.h src/*.swift build/Bridge.o -framework Carbon -framework IOKit -lz -o build/SquareLight
install -m 755 build/SquareLight "$app/MacOS/"
if [ -f SquareLight.icns ]; then cp SquareLight.icns "$app/Resources/"; fi
codesign --force --sign - "$app/.."
codesign --verify --deep --strict "$app/.."
