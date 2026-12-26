#!/bin/sh
# Builds Farscreen.app and puts it into ~/Applications (it has to be on the inner disk: nothing on the Seagate can start with the Mac).   app/build.sh
set -e; cd "$(dirname "$0")/.."; . ./env.sh; out=build/Farscreen.app; to="$HOME/Applications/Farscreen.app"
blood build farscreen.serve.main -o build/farscreen
rm -rf "$out"; mkdir -p "$out/Contents/MacOS" "$out/Contents/Helpers" "$out/Contents/Resources" build/Farscreen.iconset
clang -fobjc-arc -O2 -Wall app/host.m -o "$out/Contents/MacOS/Farscreen" -framework Cocoa -framework ServiceManagement -framework ApplicationServices
cp build/farscreen "$out/Contents/Helpers/farscreen-serve"; cp app/Info.plist "$out/Contents/"
swift tools/icon.swift build/icon.ico build/icon.png; for n in 16 32 128 256; do sips -z $n $n build/icon.png --out build/Farscreen.iconset/icon_${n}x$n.png >/dev/null; done; cp build/Farscreen.iconset/icon_32x32.png build/Farscreen.iconset/icon_16x16@2x.png; cp build/Farscreen.iconset/icon_256x256.png build/Farscreen.iconset/icon_128x128@2x.png
iconutil -c icns build/Farscreen.iconset -o "$out/Contents/Resources/Farscreen.icns"
# Always the same signature, or macOS would ask for screen, mouse and keys again after every build.
id=$(security find-identity -v -p codesigning | sed -n 's/.*) \([0-9A-F]\{40\}\) "Apple Development.*/\1/p' | head -1); [ -n "$id" ] || { echo "no signing identity: it will be signed without one, and macOS asks again after each build"; id=-; }
xattr -cr "$out"; codesign --force --sign "$id" --identifier local.farscreen.serve "$out/Contents/Helpers/farscreen-serve"; codesign --force --sign "$id" "$out"; codesign --verify --strict --deep "$out"
pkill -x Farscreen && sleep 1 || true   # (its server goes with it)
rm -rf "$to"; ditto "$out" "$to"; echo "$to is ready"
