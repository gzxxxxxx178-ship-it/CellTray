#!/bin/zsh
set -eu
cd "${0:A:h}"
export MACOSX_DEPLOYMENT_TARGET=13.0
mkdir -p ../build ../dist
stage=$(mktemp -d "$PWD"/../build/mac.XXXXXX)
trap 'rm -rf "$stage"' EXIT
app="$stage/CellTray.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp Info.plist "$app/Contents/"
cp ../LICENSE ../src/LICENSE-BatteryHub.txt "$app/Contents/Resources/"
for arch in arm64 x86_64; do
    target="$arch-apple-macos13.0"
    for src in Transport.cpp ../src/Protocols.cpp; do
        xcrun clang++ -std=c++17 -target "$target" -O2 -c "$src" -o "$stage/${src:t}.o"
    done
    xcrun swiftc -module-cache-path "${TMPDIR:-/tmp}/celltray-modules" -O -target "$target" \
        -import-objc-header Bridge.h *.swift "$stage"/*.o -lc++ -framework IOKit -o "$stage/$arch"
done
xcrun lipo -create "$stage/arm64" "$stage/x86_64" -output "$app/Contents/MacOS/CellTray"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
"$app/Contents/MacOS/CellTray" --test
ditto -c -k --keepParent --norsrc "$app" "$stage/CellTray-macOS.zip"
if [[ -e ../dist/CellTray.app ]]; then
    mv ../dist/CellTray.app "$stage/old.app"
fi
mv "$app" "$stage/CellTray-macOS.zip" ../dist/
cd ../dist
shasum -a 256 CellTray-macOS.zip > CellTray-macOS.zip.sha256
cat CellTray-macOS.zip.sha256
echo "已生成 $PWD/CellTray.app"
