# The protocol of Vault Drop, version 1

What two browsers say to each other, and what they say to the server. The code is in `public/lib/secure.js` (keys), `net.js`
(connections), `transfer.js` (files) and `server/index.js`.

## 1. Meeting

Each page makes 16 random bytes, `key`, which last as long as the page. Its number is
`id = first 24 hex digits of SHA-256("vault-drop|" + key)`. Since only the owner knows `key`, nobody can take the number of another.

A WebSocket goes to `/ws/near` (the devices that share the public IPv4 address, or the first 64 bits of the IPv6 one) or to
`/ws/<CODE>`, six characters of `23456789ABCDEFGHJKLMNPQRSTUVWXYZ`. Two devices that have verified each other also meet in `/ws/pair-<32 hex>`, the
first 32 digits of `HMAC-SHA-256(secret they share, "vault-drop meeting " + UTC date)`: it works even when the public addresses differ. The name of the room is a SHA-256 with a secret of the server.

| From the page | From the server |
|---|---|
| `{t:"join", key}` | `{t:"peers", id, list}` to who enters, `{t:"join", id}` to the others |
| `{t:"sig", to, data}` | `{t:"sig", from, data}` to that device |
| `ping` | `pong` |
| | `{t:"leave", id}`; close 4000 if the same page came in again |

Limits: 32 devices in a room, 24 KB per message, 240 messages in ten seconds, 120 new connections per minute from an address. A device silent for 150 seconds is taken out of the room.

`data` is `{n, d}` (description) or `{n, c}` (candidate), where `n` is a random number for each attempt. The device with the
smaller `id` calls; the other may ask for a call with `{again: 1}`. `iceServers` is empty, and of the candidates that arrive only
`.local` names, private IPv4 and local IPv6 addresses are used: nobody can make a device contact a server on the Internet.

The link and the QR code are `/app/?room=<CODE>#k=<16 random bytes, base64url>`. The part after `#` is never sent to a server.

## 2. Keys

On the data channel, ordered and reliable, as JSON text:

1. `{h:1, v:1, commit}`: each side makes a temporary ML-KEM-1024 + X25519 pair and sends
   `SHA-256("vault-drop commit|" + publicKey + "|" + nonce)`.
2. `{h:2, key, nonce}`: sent only after having received the commitment of the other side, which is then checked.
3. `{h:3, box}`: 32 random bytes encrypted for the key of the other side, in Simple Vault format 4, post-quantum.

`transcript = SHA-256("vault-drop 1|" + the two ids + "|" + key|nonce of the first + "|" + key|nonce of the second)`. "First" is the
smaller id. The two secrets, in this order, go through HKDF-SHA-512 with `transcript` as salt and give:

| Info | Use |
|---|---|
| `vault-drop first to second`, `vault-drop second to first` | AES-256-GCM keys, one for each direction |
| `vault-drop remember` | 32 bytes to recognise the device at the next connection |

The six digits are the first 32 bits of `SHA-256("vault-drop digits" + transcript)`, modulo 1 000 000. Because of the commitment, who
sits in the middle has one attempt in a million for each connection, and cannot look for a good key.

## 3. Encrypted messages

Every message is `kind (1 byte) + content` in AES-256-GCM. The IV is 4 zero bytes and a 64-bit counter that starts from zero in each
direction. The counter is not sent: a message lost, repeated or moved does not open and closes the line.

- kind 0: JSON, or its last part. Kind 2: a part of a long JSON, other parts follow (24 MB at most).
- kind 1: data. 4 bytes with the number of the transfer, then the bytes of the file.

The first message is `{t:"hello", ping: 1, profile, proofs}`. Who sends `ping: 1` answers `{t:"ping"}` with `{t:"pong"}`: after a
sleep this tells at once whether the line is still alive. A proof is
`first 32 hex digits of HMAC-SHA-256(secret, "vault-drop proof " + a|b + "|" + transcript)` for each secret known: the one of the QR
code, those of verified devices, and the one of the previous connection. A right proof shows that the other side has the same
secret and that nobody changed the keys.

`profile` is `{name, color, kind, vaultOnly, key}`, where `key` is the Simple Vault public key, if the person loaded one.

## 4. Transfers

| Message | Meaning |
|---|---|
| `offer {id, mode, own, keyId, inside, note, total, items: [[path, size, type]]}` | what would be sent |
| `yes {id, i, at, sum}` | accepted; start from byte `at` of file `i`. Also used to go on after a drop |
| `no {id}` | refused |
| `file {id, i, at}` | the data that follow belong to file `i`, from byte `at` |
| data | pieces of the file, in order |
| `got {id, n}` | bytes received so far, about five times a second |
| `end {id, i, sha}` | end of the file, with its SHA-256 |
| `fin {id}`, `all {id}` | everything sent, everything received and checked |
| `hold {id, owner, on}` | pause, from either side |
| `stop {id, owner, why}` | stopped |

At most 48 MB travel without an answer. When the line drops, the two sides keep the transfer, connect again with new keys, and the
receiver sends `yes` with the point it has reached. Both sides first repeat their `hold`; who no longer has that transfer answers `all`
or `stop`, so that nobody waits for something that has ended. The sender reads the earlier part again, so that the SHA-256 covers the whole file.

`mode` is `direct`, `password` or `pq`. In the last two the item is one `.vault` in Simple Vault format 4; several files are first
joined in a ZIP. With `pq` the key is the temporary one of the other side (`keyId`) and the vault opens by itself, or, if `own` is
true, the public key in its profile.

Other messages: `text` and `ask` for texts and requests, `match` when one side has confirmed the six digits, `profile` when the name changes, `wave` to shake a screen.
