# Changelog

## 1.0.1 — 2027-01-02

- Devices find each other again in about 2 seconds after a phone has slept. Before, the page did not notice that its line was dead and could take minutes.
- A failed attempt starts over after 5 seconds instead of 15-20, and never gives up while the other device is there.
- Wi-Fi networks that lose some messages: the local names are asked for again.
- Verified devices find each other even with different public addresses (IPv4 and IPv6, VPN, Private Relay).
- Security: only addresses of the local network are accepted from the other side; a limit on repeated calls; silent devices leave the room.

## 1.0.0 — 2027-01-02

First version.

- Files, folders and texts sent directly between browsers on the same local network, with WebRTC and no relay server.
- Devices shown as bubbles; QR code, link or six-character code when they do not see each other.
- Second end-to-end layer (ML-KEM-1024 and X25519, AES-256-GCM) with six digits to compare, automatic with the QR code.
- Three ways to send: direct, in a .vault with a password, in a .vault for the other device (post-quantum).
- Ask for a file, receive only .vault files, own Simple Vault public key.
- Pause, resume, going on after the line drops, SHA-256 of every file, speed and time left.
- Name and colour, visibility, verified and blocked devices, place and date removed from photos.
- English and Italian, light, dark and automatic theme.
