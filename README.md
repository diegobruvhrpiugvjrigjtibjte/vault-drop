# Vault Drop

[English](README.md) · [Italiano](README.it.md)

Sends files and folders straight from one device to another on the same Wi-Fi. The devices appear as bubbles: drop a file on one and
it goes there, encrypted, without an upload and without an account. It runs in the browser and is free.

**App:** https://drop.vaultsemplice.com/

![Four bubbles with the names of the devices nearby, and your own at the bottom](public/img/drop-light.webp)

![A file dragged towards a bubble](docs/drag.webp)

## Download

- [Latest release](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/latest): a zip of the ready-to-serve site and its server, with its SHA-256
- SHA-256 of 1.0.0: `5b6d5f4b49cdf84c2588ee99c7748c8c5146bd7d7271ed38bd0039b68af47742`
- [VirusTotal analysis](https://www.virustotal.com/gui/file/5b6d5f4b49cdf84c2588ee99c7748c8c5146bd7d7271ed38bd0039b68af47742)
- [Guide with PDF, in five languages](https://documentation.vaultsemplice.com/?guide=drop)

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
- Both pages must stay open
- A `.vault` can hold up to 400 MB per transfer. Direct sending has no limit set by us, but without a folder the browser keeps the
  files until they are saved
- Tested in Chrome on a computer, between two separate browsers on the same machine, where 63 MB took about 10–14 seconds on an old
  Intel i5. **Not yet tested between real devices, on phones, or in Firefox and Safari**

## Run it locally

```bash
npm run check   # every file the pages load exists, no private data in the site
npm test        # keys, altered messages, paths, zip, photos, transfers, drops, rules of the server
npm run dev     # the site and its server on this computer, with wrangler (downloaded by npx)
```

Node.js 20 or later. There is no build step. To publish your own copy change the address in `server/index.js` and in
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
tests/                           Automatic tests, and two real browsers that talk
PROTOCOL.md                      The messages
```

Other people's work, served from this site: [noble](https://github.com/paulmillr/noble-post-quantum) (MIT) inside the engine,
[hash-wasm](https://github.com/Daninet/hash-wasm) (MIT), icons from Font Awesome Free (CC BY 4.0).

## Documents

- [The protocol](PROTOCOL.md) · [Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Security policy](SECURITY.md)
- [License](LICENSE), [additional permissions](PERMISSIONS.md), [commercial license](COMMERCIAL.md)

## License

Copyright 2027 Diego Lacarbonara. The code is public but it is not open source: it is released under the [PolyForm Noncommercial License 1.0.0](LICENSE), like Vault Semplice, with [additional permissions](PERMISSIONS.md). The site drop.vaultsemplice.com is free for everyone, also for work, and your files are yours. Anyone may read and test the code. Putting the code in a product or service that makes money needs a [commercial license](COMMERCIAL.md). By sending a contribution you agree that Diego Lacarbonara may distribute it under the license of this repository and under commercial licenses.

Part of the [Vault Semplice](https://vaultsemplice.com/progetti) projects.
