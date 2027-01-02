# Vault Drop

[English](README.md) · [Italiano](README.it.md)

Sends files and folders straight from one device to another on the same Wi-Fi. The devices appear as bubbles: drop a file on one and
it goes there, encrypted, without an upload and without an account. It is free and runs in the browser or as an app for Windows, macOS, Linux and Android; the two talk to each other.

**App:** https://drop.vaultsemplice.com/

![Four bubbles with the names of the devices nearby, and your own at the bottom](public/img/drop-light.webp)

![A file dragged towards a bubble](docs/drag.webp)

| Windows | macOS |
|---|---|
| ![The app on Windows](docs/windows.webp) | ![The app on macOS](docs/macos.webp) |

| Linux | Android |
|---|---|
| ![The app on Linux, dark theme](docs/linux.webp) | ![The app on Android](docs/android.webp) |

## Download

| System | Needs | File |
|---|---|---|
| **Windows** | Windows 10 (1809 or later) or 11; no administrator needed | [x64](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-windows-x64-setup.exe) · [ARM64](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-windows-arm64-setup.exe) |
| **macOS** | macOS 11 or later, Apple silicon and Intel | [.dmg](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-macos-universal.dmg) |
| **Linux x64** | Ubuntu 22.04, Debian 12, Fedora 36 or later | [.deb](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-x64.deb) · [.tar.gz](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-x64.tar.gz) |
| **Linux ARM64** | as above, Raspberry Pi and others | [.deb](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-arm64.deb) · [.tar.gz](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-arm64.tar.gz) |
| **Android** | Android 11 or later | [.apk](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-android.apk) |
| **iPhone, all the others** | an up-to-date browser | [drop.vaultsemplice.com/app](https://drop.vaultsemplice.com/app/) |

On macOS and Linux one command downloads the app, checks its SHA-256 and installs it:

```bash
curl -fsSL https://drop.vaultsemplice.com/install.sh | sh
```

The SHA-256 of every file is in `SHA256SUMS.txt` of the [release](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/latest), and with the VirusTotal
analyses on the [download page](https://drop.vaultsemplice.com/download/#check). There is also a zip of the ready-to-serve site with its server.

### If a warning appears, or it does not start

The apps do not come from a store and have no paid certificate, so the first time the system says that it does not know them.

- **Windows**: if "Windows protected your PC" appears: More info > **Run anyway**. When the firewall asks, allow the **private networks**,
  otherwise no device appears. Smart App Control of Windows 11 refuses every unsigned program: do not turn it off, use the browser.
- **macOS**: press Done, then System Settings > Privacy & Security > **Open Anyway** (macOS 14 or earlier: Control-click the app, Open).
  Allow the local network, otherwise no device appears: Privacy & Security > Local Network > Vault Drop.
- **Linux**: `sudo apt install ./Vault-Drop-1.1.0-linux-x64.deb`, or `./install.sh` in the folder of the archive. If `libgtk-3.so.0` is
  missing: `sudo apt install libgtk-3-0`, `sudo dnf install gtk3` or `sudo pacman -S gtk3`.
- **Android**: allow installs from this source. If Play Protect does not know the app: More details > **Install anyway**. On Samsung turn
  off Auto Blocker while you install.

[All the steps](https://drop.vaultsemplice.com/download/) · [Guide with PDF, in five languages](https://documentation.vaultsemplice.com/?guide=drop)

## What it does

- Files, whole folders, texts and links, to one device or to everyone
- QR code, link or six-character code when the devices do not see each other
- Direct WebRTC with a **second end-to-end layer** (ML-KEM-1024 and X25519, AES-256-GCM) and six digits to check who is there;
  with the QR code the check is automatic
- **Three ways to send**: direct, closed in a `.vault` with a password, or in a `.vault` made only for the other device
- Ask for a file, receive only `.vault` files, use your own Simple Vault public key
- Progress, speed, time left, pause, stop; the transfer goes on after the line drops
- SHA-256 of every file, place and date removed from photos on request
- Straight into a folder in Chrome and Edge on computers, so large files do not stay in memory
- Your name and colour, invisible mode, verified and blocked devices
- "Share" from other Android apps once installed, English and Italian, light and dark

## What the server does

`server/index.js` only lets two browsers find each other. It never receives files, names of files, texts or the name you have chosen,
and there are no relay servers: if the two devices cannot reach each other, the transfer does not start. Details in [SECURITY.md](SECURITY.md).

## Limits

- Same local network only. Guest networks, VPNs and some offices keep devices apart
- Internet is needed to open the page and to let the devices meet
- Page or app must stay open on both devices
- A `.vault` can hold up to 400 MB per transfer. Direct sending has no limit set by us, but without a folder the browser keeps the
  files until they are saved
- Tested in Chrome on a computer, between two separate browsers on the same machine, where 63 MB took about 10–14 seconds on an old
  Intel i5. **Not yet tested between real devices, on phones, or in Firefox and Safari**
- The apps were tested on GitHub machines with Windows Server 2025 (x64), Windows 11 (ARM64), macOS 15 and Ubuntu 22.04, on a Mac with an Intel processor, and on an emulator with
  Android 16. **Not yet tested on real phones, on a real Windows computer, nor on other Linux desktops**. There is no app for iPhone

## Run it locally

```bash
npm run check   # every file the pages load exists, no private data in the site
npm test        # keys, altered messages, paths, zip, photos, transfers, drops, rules of the server
npm run dev     # the site and its server on this computer, with wrangler (downloaded by npx)
```

Node.js 20 or later. The site has no build step; to build the apps see [apps/README.md](apps/README.md). To publish your own copy change the address in `server/index.js` and in
`public/_headers`, and set a secret with `npx wrangler secret put PEPPER`.

## Structure

```text
public/
  index.html, guide/, privacy/   Site
  app/                           Application: app.js, sea.js (the bubbles), kit.js, words.js
  lib/
    secure.js                    Agreement on the keys and encrypted messages
    net.js                       Finding devices and keeping the connections
    transfer.js                  Offers, files, checks, going on after a drop
    files.js                     Folders, safe paths, zip, photos
    vault-worker.js              Makes and opens .vault files
    qr.js                        Draws the code
  sw.js                          Only for "Share" on Android
  vendor/                        Simple Vault engine and SHA-256, with their licences
server/index.js                  Lets two browsers meet
apps/                            The apps: core in C++, Windows, macOS, Linux, Android (see apps/README.md)
tests/                           Automatic tests, and two real browsers that talk
PROTOCOL.md                      The messages
```

Other people's work, served from this site: [noble](https://github.com/paulmillr/noble-post-quantum) (MIT) inside the engine,
[hash-wasm](https://github.com/Daninet/hash-wasm) (MIT), icons from Font Awesome Free (CC BY 4.0).

## Documents

- [The protocol](PROTOCOL.md) · [The apps](apps/README.md) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Security policy](SECURITY.md)
- [License](LICENSE), [additional permissions](PERMISSIONS.md), [commercial license](COMMERCIAL.md)

## License

Copyright 2027 Diego Lacarbonara. The code is public but it is not open source: it is released under the [PolyForm Noncommercial License 1.0.0](LICENSE), like Vault Semplice, with [additional permissions](PERMISSIONS.md). The site drop.vaultsemplice.com is free for everyone, also for work, and your files are yours. Anyone may read and test the code. Putting the code in a product or service that makes money needs a [commercial license](COMMERCIAL.md). By sending a contribution you agree that Diego Lacarbonara may distribute it under the license of this repository and under commercial licenses.

Part of the [Vault Semplice](https://vaultsemplice.com/progetti) projects.
