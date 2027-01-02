#!/bin/bash
# Builds Vault Drop for macOS.   ./build.sh <version> <folder of the libraries> <work folder> [architectures]
# The app is for both kinds of Mac (x86_64 arm64) unless only one is asked for. See apps/README.md.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; VERSION="$1"; mkdir -p "$2" "$3"; DEPS="$(cd "$2" && pwd)"; OUT="$(cd "$3" && pwd)"; ARCHS="${4:-x86_64 arm64}"
APP="$OUT/Vault Drop.app"; rm -rf "$APP"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
BINS=()
for A in $ARCHS; do
  bash "$HERE/../core/deps.sh" "darwin64-$A-cc" "$DEPS"
  cmake -S "$HERE/../core" -B "$OUT/core-$A" ${GENERATOR:+-G "$GENERATOR"} -DDEPS="$DEPS" -DOPENSSL_TARGET="darwin64-$A-cc" -DCMAKE_OSX_ARCHITECTURES="$A" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DVERSION_NAME="$VERSION" -DCORE_TESTS=OFF > "$OUT/cmake-$A.log"
  cmake --build "$OUT/core-$A" --parallel 4 > "$OUT/core-$A.log" || { tail -30 "$OUT/core-$A.log"; exit 1; }
  LIBS=$(find "$OUT/core-$A" -name '*.a')
  swiftc -O -target "$A-apple-macos11.0" -import-objc-header "$HERE/../core/src/api.h" "$HERE"/src/*.swift -o "$OUT/drop-$A" $LIBS \
    "$DEPS/openssl-darwin64-$A-cc/lib/libssl.a" "$DEPS/openssl-darwin64-$A-cc/lib/libcrypto.a" -lc++
  BINS+=("$OUT/drop-$A")
done
lipo -create "${BINS[@]}" -output "$APP/Contents/MacOS/Vault Drop"
strip -x "$APP/Contents/MacOS/Vault Drop"
sed "s/@VERSION@/$VERSION/g" "$HERE/Info.plist" > "$APP/Contents/Info.plist"
cp "$HERE/AppIcon.icns" "$APP/Contents/Resources/"
cp "$HERE/../../LICENSE" "$APP/Contents/Resources/LICENSE.txt"; cp "$HERE/../LICENSES.txt" "$APP/Contents/Resources/LICENSES.txt"
# without a paid Apple certificate: the signature only says that nothing has been changed since the build
codesign --force --options runtime --sign - --identifier com.vaultsemplice.drop "$APP"
codesign --verify --strict "$APP"
DMG="$OUT/Vault-Drop-$VERSION-macos-universal.dmg"; D="$OUT/dmg"; rm -rf "$D" "$DMG"; mkdir "$D"
cp -R "$APP" "$D/"; ln -s /Applications "$D/Applications"; cp "$HERE/Read me - Leggimi.txt" "$D/"
# hdiutil sometimes finds the disk busy
for n in 1 2 3; do hdiutil create -quiet -volname "Vault Drop" -srcfolder "$D" -format UDZO -fs HFS+ "$DMG" && break; [ $n = 3 ] && exit 1; sleep 5; done
rm -rf "$D"; echo "ready: $DMG"
