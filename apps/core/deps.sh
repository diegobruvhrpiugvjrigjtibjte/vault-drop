#!/bin/bash
# Downloads the two libraries of the core at a fixed version, checks them, and builds OpenSSL as static libraries.
#   core/deps.sh <target> <folder>
# Targets: darwin64-x86_64-cc  darwin64-arm64-cc  linux-x86_64  linux-aarch64  android-arm64  android-arm  android-x86_64
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; TARGET="$1"; mkdir -p "$2"; DIR="$(cd "$2" && pwd)"
OPENSSL=3.5.10
OPENSSL_SHA=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
RTC=v0.25.1
RTC_COMMIT=a4baabcb729bad013abf4770aa0863d17a014f4e

cd "$DIR"
if [ ! -d libdatachannel ]; then
  git -c advice.detachedHead=false clone -q --depth 1 --branch "$RTC" --recurse-submodules --shallow-submodules https://github.com/paullouisageneau/libdatachannel.git
fi
[ "$(git -C libdatachannel rev-parse HEAD)" = "$RTC_COMMIT" ] || { echo "libdatachannel: unexpected commit" >&2; exit 1; }
# the firewall of macOS can shut the UDP socket of an app: the reason is written in the patch
if ! grep -q udp_reopen libdatachannel/deps/libjuice/src/udp.c; then git -C libdatachannel/deps/libjuice apply "$HERE/third_party/libjuice-macos.patch"; fi

OUT="$DIR/openssl-$TARGET"
if [ ! -f "$OUT/lib/libssl.a" ]; then
  [ -f openssl.tgz ] || curl -sSfL --retry 3 -o openssl.tgz "https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL/openssl-$OPENSSL.tar.gz"
  GOT="$( (sha256sum openssl.tgz 2>/dev/null || shasum -a 256 openssl.tgz) | cut -d' ' -f1)"
  [ "$GOT" = "$OPENSSL_SHA" ] || { echo "OpenSSL: wrong SHA-256" >&2; exit 1; }
  rm -rf "build-$TARGET"; mkdir "build-$TARGET"; tar xzf openssl.tgz -C "build-$TARGET" --strip-components 1
  cd "build-$TARGET"
  EXTRA=""
  case "$TARGET" in
    darwin64-*) export MACOSX_DEPLOYMENT_TARGET=11.0 ;;
    android-*) EXTRA="-D__ANDROID_API__=30"; export PATH="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/$(ls "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt" | head -1)/bin:$PATH" ;;
  esac
  ./Configure "$TARGET" $EXTRA no-shared no-apps no-tests no-docs no-module no-legacy no-engine no-ssl3 no-tls1 no-tls1_1 no-comp no-srp no-psk \
    no-idea no-seed no-camellia no-aria no-cast no-bf no-rc2 no-rc4 no-md4 no-mdc2 no-whirlpool no-gost no-sm2 no-sm3 no-sm4 \
    --prefix="$OUT" --openssldir=/nonexistent --libdir=lib > configure.log 2>&1 || { tail -20 configure.log; exit 1; }
  make -j"$(getconf _NPROCESSORS_ONLN)" build_libs > make.log 2>&1 || { tail -30 make.log; exit 1; }
  make install_dev > install.log 2>&1 || { tail -20 install.log; exit 1; }
  cd ..; rm -rf "build-$TARGET"
fi
echo "ready: $OUT"
