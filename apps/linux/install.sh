#!/bin/sh
# Installs Vault Drop for the current user only: no administrator password.   ./install.sh   |   ./install.sh --remove
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"; ID=com.vaultsemplice.drop
BIN="$HOME/.local/bin"; SHARE="${XDG_DATA_HOME:-$HOME/.local/share}"
case "${LC_ALL:-${LC_MESSAGES:-${LANG:-en}}}" in it*) IT=1 ;; *) IT=0 ;; esac
say() { if [ $IT = 1 ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }
refresh() {
  if command -v update-desktop-database >/dev/null 2>&1; then update-desktop-database -q "$SHARE/applications" || true; fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then gtk-update-icon-cache -q -t -f "$SHARE/icons/hicolor" 2>/dev/null || true; fi
}
if [ "${1:-}" = "--remove" ]; then
  rm -f "$BIN/vault-drop" "$SHARE/applications/$ID.desktop"
  for n in 48 128 256 512; do rm -f "$SHARE/icons/hicolor/${n}x$n/apps/$ID.png"; done
  refresh; say "Vault Drop has been removed. The files you received are still in Downloads/Vault Drop." "Vault Drop è stato rimosso. I file ricevuti restano in Scaricati/Vault Drop."; exit 0
fi
if [ "$(id -u)" = 0 ]; then say "Run it without sudo: it installs only for you." "Avvialo senza sudo: installa solo per te." >&2; exit 1; fi
mkdir -p "$BIN" "$SHARE/applications"
install -m 755 "$HERE/vault-drop" "$BIN/vault-drop"
sed "s|^Exec=.*|Exec=\"$BIN/vault-drop\" %F|" "$HERE/$ID.desktop" > "$SHARE/applications/$ID.desktop"
for n in 48 128 256 512; do mkdir -p "$SHARE/icons/hicolor/${n}x$n/apps"; install -m 644 "$HERE/icons/$n.png" "$SHARE/icons/hicolor/${n}x$n/apps/$ID.png"; done
refresh
MISSING="$(ldd "$BIN/vault-drop" 2>/dev/null | grep 'not found' || true)"
if [ -n "$MISSING" ]; then
  say "Installed, but this system lacks something:" "Installato, ma a questo sistema manca qualcosa:"; printf '%s\n' "$MISSING"
  say "Install GTK 3: sudo apt install libgtk-3-0 (Debian, Ubuntu) | sudo dnf install gtk3 (Fedora) | sudo pacman -S gtk3 (Arch)" "Installa GTK 3: sudo apt install libgtk-3-0 (Debian, Ubuntu) | sudo dnf install gtk3 (Fedora) | sudo pacman -S gtk3 (Arch)"; exit 1
fi
say "Ready: open Vault Drop from the applications menu, or type $BIN/vault-drop" "Pronto: apri Vault Drop dal menu delle applicazioni, oppure scrivi $BIN/vault-drop"
