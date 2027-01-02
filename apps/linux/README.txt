VAULT DROP FOR LINUX

Open a terminal in this folder and type:   ./install.sh
It installs only for you, without an administrator password. To remove it:   ./install.sh --remove
You can also try it without installing:   ./vault-drop

If it does not start
- "Permission denied":  chmod +x install.sh vault-drop
- "libgtk-3.so.0: cannot open shared object file": GTK 3 is missing.
    Debian, Ubuntu, Mint   sudo apt install libgtk-3-0
    Fedora                 sudo dnf install gtk3
    Arch                   sudo pacman -S gtk3
- "GLIBC_2.35 not found": the system is older than Ubuntu 22.04 or Debian 12. Use https://drop.vaultsemplice.com/app/ in the browser.
- It does not see the other devices: same Wi-Fi, no VPN, no guest network. If you use a firewall, let it accept UDP from the local network.
Check the download: compare its SHA-256 (sha256sum <file>) with SHA256SUMS.txt of the release.


VAULT DROP PER LINUX

Apri un terminale in questa cartella e scrivi:   ./install.sh
Installa solo per te, senza password di amministratore. Per toglierlo:   ./install.sh --remove
Puoi anche provarlo senza installarlo:   ./vault-drop

Se non si avvia
- "Permesso negato":  chmod +x install.sh vault-drop
- "libgtk-3.so.0: cannot open shared object file": manca GTK 3.
    Debian, Ubuntu, Mint   sudo apt install libgtk-3-0
    Fedora                 sudo dnf install gtk3
    Arch                   sudo pacman -S gtk3
- "GLIBC_2.35 not found": il sistema è più vecchio di Ubuntu 22.04 o Debian 12. Usa https://drop.vaultsemplice.com/app/ nel browser.
- Non vede gli altri dispositivi: stesso Wi-Fi, niente VPN, niente rete ospiti. Se usi un firewall, lascia entrare UDP dalla rete locale.
Controlla il file scaricato: confronta la sua SHA-256 (sha256sum <file>) con SHA256SUMS.txt della versione pubblicata.
