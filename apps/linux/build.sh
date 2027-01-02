#!/bin/bash
# Builds Vault Drop for Linux: a .deb and a .tar.gz.   ./build.sh <version> <folder of the libraries> <work folder>
# Needs: g++ cmake make perl pkg-config libgtk-3-dev. See apps/README.md.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; VERSION="$1"; mkdir -p "$2" "$3"; DEPS="$(cd "$2" && pwd)"; OUT="$(cd "$3" && pwd)"; ID=com.vaultsemplice.drop
case "$(uname -m)" in x86_64) SSL=linux-x86_64; DEB=amd64; TAR=x64 ;; aarch64) SSL=linux-aarch64; DEB=arm64; TAR=arm64 ;; *) echo "unknown machine" >&2; exit 1 ;; esac
bash "$HERE/../core/deps.sh" $SSL "$DEPS"
cmake -S "$HERE" -B "$OUT/build" -DDEPS="$DEPS" -DOPENSSL_TARGET=$SSL -DVERSION_NAME="$VERSION" > "$OUT/cmake.log"
cmake --build "$OUT/build" --parallel 4 > "$OUT/build.log" 2>&1 || { grep -E 'error|Error' -A4 "$OUT/build.log" | head -80; exit 1; }
grep 'warning:' "$OUT/build.log" | grep apps/ | sort -u | head -20 || true
strip -o "$OUT/vault-drop" "$OUT/build/vault-drop"

P="$OUT/deb"; rm -rf "$P"; mkdir -p "$P/DEBIAN" "$P/usr/bin" "$P/usr/share/applications" "$P/usr/share/doc/vault-drop"
install -m 755 "$OUT/vault-drop" "$P/usr/bin/"; install -m 644 "$HERE/$ID.desktop" "$P/usr/share/applications/"
for n in 48 128 256 512; do install -D -m 644 "$HERE/icons/$n.png" "$P/usr/share/icons/hicolor/${n}x$n/apps/$ID.png"; done
install -m 644 "$HERE/../../LICENSE" "$P/usr/share/doc/vault-drop/copyright"; install -m 644 "$HERE/../LICENSES.txt" "$P/usr/share/doc/vault-drop/"
cat > "$P/DEBIAN/control" <<C
Package: vault-drop
Version: $VERSION
Architecture: $DEB
Maintainer: Vault Semplice <info@vaultsemplice.com>
Installed-Size: $(du -sk "$P/usr" | cut -f1)
Depends: libc6 (>= 2.35), libgtk-3-0t64 (>= 3.24) | libgtk-3-0 (>= 3.24)
Recommends: libcanberra-gtk3-module, pulseaudio-utils | pipewire-bin | alsa-utils
Section: net
Priority: optional
Homepage: https://drop.vaultsemplice.com
Description: send files, folders and text to the devices on the same Wi-Fi
 Vault Drop sends files directly from one device to another, without an
 account and without leaving copies on a server. It can also close them in
 a .vault with a password or with post-quantum encryption.
C
find "$P" -type d -exec chmod 755 {} +
dpkg-deb --root-owner-group -Zxz --build "$P" "$OUT/Vault-Drop-$VERSION-linux-$TAR.deb" > /dev/null
T="$OUT/Vault-Drop-$VERSION-linux-$TAR"; rm -rf "$T"; mkdir -p "$T/icons"
cp "$OUT/vault-drop" "$HERE/install.sh" "$HERE/$ID.desktop" "$HERE/../LICENSES.txt" "$T/"; cp "$HERE/../../LICENSE" "$T/LICENSE.txt"; cp "$HERE"/icons/*.png "$T/icons/"; cp "$HERE/README.txt" "$T/"; chmod 755 "$T/install.sh" "$T/vault-drop"
tar -C "$OUT" --owner=0 --group=0 -czf "$T.tar.gz" "$(basename "$T")"
ls -l "$OUT"/*.deb "$OUT"/*.tar.gz
