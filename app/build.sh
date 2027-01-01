#!/bin/sh
# Builds Bloodsekai.app and puts it into ~/Applications (it has to be on the inner disk: nothing on an external one can start with the Mac).   app/build.sh
# app/build.sh release   makes build/Bloodsekai-<version>-mac.zip for everybody instead and installs nothing: signed with a "Developer ID Application" certificate and notarized by Apple.
#                        Once before: xcrun notarytool store-credentials bloodsekai   (it asks for the Apple ID, the team and an app-specific password, and keeps them in the keychain)
set -e; cd "$(dirname "$0")/.."; . ./env.sh; export MACOSX_DEPLOYMENT_TARGET=15.0; mkdir -p build; out=build/Bloodsekai.app; to="$HOME/Applications/Bloodsekai.app"
blood build bloodsekai.serve.main -o build/bloodsekai
rm -rf "$out"; mkdir -p "$out/Contents/MacOS" "$out/Contents/Helpers" "$out/Contents/Resources" build/Bloodsekai.iconset
clang -fobjc-arc -O2 -Wall app/host.m -o "$out/Contents/MacOS/Bloodsekai" -framework Cocoa -framework ServiceManagement -framework ApplicationServices
cp build/bloodsekai "$out/Contents/Helpers/bloodsekai-serve"; cp app/Info.plist "$out/Contents/"
swift tools/icon.swift build/icon.ico build/icon.png; for n in 16 32 128 256; do sips -z $n $n build/icon.png --out build/Bloodsekai.iconset/icon_${n}x$n.png >/dev/null; done; cp build/Bloodsekai.iconset/icon_32x32.png build/Bloodsekai.iconset/icon_16x16@2x.png; cp build/Bloodsekai.iconset/icon_256x256.png build/Bloodsekai.iconset/icon_128x128@2x.png
iconutil -c icns build/Bloodsekai.iconset -o "$out/Contents/Resources/Bloodsekai.icns"
if [ "$1" = release ]; then
    # BLOODSEKAI_SIGN=- rehearses it without a certificate (and then nothing goes to Apple).
    id=${BLOODSEKAI_SIGN:-$(security find-identity -v -p codesigning | sed -n 's/.*) \([0-9A-F]\{40\}\) "Developer ID Application.*/\1/p' | head -1)}; [ -n "$id" ] || { echo "no Developer ID Application certificate in the keychain"; exit 1; }
    stamp=--timestamp; [ "$id" = - ] && stamp=--timestamp=none
    xattr -cr "$out"; codesign --force --options runtime $stamp --sign "$id" --identifier local.bloodsekai.serve "$out/Contents/Helpers/bloodsekai-serve"; codesign --force --options runtime $stamp --sign "$id" "$out"; codesign --verify --strict --deep "$out"
    zip="build/Bloodsekai-$(plutil -extract CFBundleShortVersionString raw app/Info.plist)-mac.zip"; rm -f "$zip"; ditto -c -k --keepParent "$out" "$zip"
    if [ "$id" = - ]; then echo "$zip is a rehearsal: not for others"; exit 0; fi
    xcrun notarytool submit "$zip" --keychain-profile bloodsekai --wait; xcrun stapler staple "$out"; spctl --assess --type execute -v "$out"
    rm -f "$zip"; ditto -c -k --keepParent "$out" "$zip"; echo "$zip is ready"; exit 0
fi
# Always the same signature, or macOS would ask for screen, mouse and keys again after every build.
id=$(security find-identity -v -p codesigning | sed -n 's/.*) \([0-9A-F]\{40\}\) "Apple Development.*/\1/p' | head -1); [ -n "$id" ] || { echo "no signing identity: it will be signed without one, and macOS asks again after each build"; id=-; }
xattr -cr "$out"; codesign --force --sign "$id" --identifier local.bloodsekai.serve "$out/Contents/Helpers/bloodsekai-serve"; codesign --force --sign "$id" "$out"; codesign --verify --strict --deep "$out"
pkill -x Bloodsekai && sleep 1 || true   # (its server goes with it)
rm -rf "$to"; ditto "$out" "$to"; echo "$to is ready"
