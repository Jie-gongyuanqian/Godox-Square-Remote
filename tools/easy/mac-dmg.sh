#!/bin/sh
# Run this file from a checkout. No Apple account, real devices or Finder automation.
set -eu
root=$(CDPATH='' cd "$(dirname "$0")/../.." && pwd)
out=${1:-"$root/dist/easy"}
mkdir -p "$out"
out=$(cd "$out" && pwd)
name=Square-Light-Mac-arm64.dmg
if [ -e "$out/$name" ]; then
    echo "目标文件已存在，请选择空输出目录。"; exit 1
fi
temp=$(mktemp -d "${TMPDIR:-/tmp}/square-light.XXXXXXXX")
mounted=no
cleanup() {
    if [ "$mounted" = yes ]; then
        hdiutil detach "$temp/mount" >/dev/null || return 1
    fi
    rm -rf "$temp"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
mkdir -p "$temp/code/src" "$temp/disk"
cd "$root/macOS/source"
cp build.sh Info.plist SquareLight.icns "$temp/code/"
cp src/Bridge.c src/Bridge.h src/*.swift "$temp/code/src/"
export CLANG_MODULE_CACHE_PATH="${CLANG_MODULE_CACHE_PATH:-$temp/clang}"
export SWIFT_MODULECACHE_PATH="${SWIFT_MODULECACHE_PATH:-$temp/clang}"
sh "$temp/code/build.sh"
app="$temp/disk/Square Light.app"
ditto --norsrc --noextattr --noqtn "$temp/code/build/Square Light.app" "$app"
exe="$app/Contents/MacOS/SquareLight"
codesign --verify --deep --strict "$app"
codesign -dv "$app" 2>&1 | grep -F 'Signature=adhoc' >/dev/null
test "$(lipo -archs "$exe")" = "arm64"
if LC_ALL=C strings "$exe" | grep -E '/Users/|/private/|/home/|/Volumes/' >/dev/null; then
    echo "构建中检测到本地路径，已停止。"; exit 1
fi
ln -s /Applications "$temp/disk/Applications"
cp -X "$root/tools/easy/首次打开说明.txt" "$temp/disk/"
if [ -f "$root/tools/easy/Finder.layout" ]; then
    cp -X "$root/tools/easy/Finder.layout" "$temp/disk/.DS_Store"
fi
# Folder conversion skips Finder layout on newer macOS. Write only to a fresh private image.
if diskutil image create blank -help 2>&1 | grep -q -- '--volumeName'; then
    diskutil image create blank --size 48m --volumeName "Square Light" "$temp/raw.dmg"
else
    hdiutil create -size 48m -type UDRW -fs HFS+ -volname 'Square Light' "$temp/raw.dmg"
fi
hdiutil attach -nobrowse -noautoopen -mountpoint "$temp/mount" "$temp/raw.dmg" >/dev/null
mounted=yes
ditto --norsrc --noextattr --noqtn "$temp/disk" "$temp/mount"
codesign --verify --deep --strict "$temp/mount/Square Light.app"
test "$(readlink "$temp/mount/Applications")" = /Applications
cmp "$temp/mount/.DS_Store" "$root/tools/easy/Finder.layout"
hdiutil detach "$temp/mount" >/dev/null
mounted=no
hdiutil convert "$temp/raw.dmg" -format UDZO -o "$temp/$name"
hdiutil verify "$temp/$name"
mv "$temp/$name" "$out/$name"
shasum -a 256 "$out/$name"
