#!/bin/sh
# Vault Drop for macOS and Linux: downloads the app from GitHub, checks its SHA-256 and installs it.
# Vault Drop per macOS e Linux: scarica l'app da GitHub, controlla la sua SHA-256 e la installa.
#   curl -fsSL https://drop.vaultsemplice.com/install.sh | sh
set -eu
main() {
  BASE="https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0"
  case "$(uname -s)" in
    Darwin)
      if [ "$(sw_vers -productVersion | cut -d. -f1)" -lt 11 ]; then echo "macOS 11 or later is needed. / Serve macOS 11 o successivo."; exit 1; fi
      FILE="Vault-Drop-1.1.0-macos-universal.dmg"; SHA="0000000000000000000000000000000000000000000000000000000000000000" ;;
    Linux)
      case "$(uname -m)" in
        x86_64|amd64) FILE="Vault-Drop-1.1.0-linux-x64.tar.gz"; SHA="0000000000000000000000000000000000000000000000000000000000000000" ;;
        aarch64|arm64) FILE="Vault-Drop-1.1.0-linux-arm64.tar.gz"; SHA="0000000000000000000000000000000000000000000000000000000000000000" ;;
        *) echo "This processor is not supported: use https://drop.vaultsemplice.com/app/ / Processore non supportato: usa https://drop.vaultsemplice.com/app/"; exit 1 ;;
      esac ;;
    *) echo "Here use the browser. / Qui usa il browser: https://drop.vaultsemplice.com/app/"; exit 1 ;;
  esac
  TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
  echo "$FILE"
  curl -fL --progress-bar -o "$TMP/$FILE" "$BASE/$FILE"
  if command -v sha256sum >/dev/null 2>&1; then GOT="$(sha256sum "$TMP/$FILE" | cut -d' ' -f1)"; else GOT="$(shasum -a 256 "$TMP/$FILE" | cut -d' ' -f1)"; fi
  if [ "$GOT" != "$SHA" ]; then echo "The file is not the original one: nothing was installed. / Il file non è quello originale: non ho installato nulla."; exit 1; fi
  if [ "$(uname -s)" = Darwin ]; then
    DEST=/Applications; [ -w "$DEST" ] || { DEST="$HOME/Applications"; mkdir -p "$DEST"; }
    if pgrep -xq "Vault Drop"; then echo "Close Vault Drop and try again. / Chiudi Vault Drop e riprova."; exit 1; fi
    hdiutil attach -quiet -nobrowse -readonly -mountpoint "$TMP/disk" "$TMP/$FILE"
    rm -rf "$DEST/Vault Drop.app"; ditto "$TMP/disk/Vault Drop.app" "$DEST/Vault Drop.app" || { hdiutil detach -quiet "$TMP/disk"; exit 1; }
    hdiutil detach -quiet "$TMP/disk"
    echo "Vault Drop is in $DEST. / Vault Drop è in $DEST."
    [ -n "${VAULT_DROP_NO_OPEN:-}" ] || open "$DEST/Vault Drop.app"
  else
    tar xzf "$TMP/$FILE" -C "$TMP"
    "$TMP/${FILE%.tar.gz}/install.sh"
  fi
}
main
