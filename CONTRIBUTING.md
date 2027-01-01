# Contributing

Thank you for your interest in Vault Drop. ([Italiano](#italiano))

1. Install Node.js 20 or later.
2. `npm run check` for the static checks, `npm test` for keys, files, transfers and the rules of the server.
3. `npm run dev` starts the site and the server on this computer. Open it in two separate browser windows, one of them private.
4. With the server running, `npm i --no-save puppeteer-core` and then `npm run browser 1` (also `2` and `3`) make two real Chrome browsers talk.

There is no build step: edit the files in `public/` and `server/` directly.

- Files, names of files, texts and the name of a person never go to the server.
- No STUN or TURN servers: a transfer stays on the local network or does not start.
- Nothing is written to the disk of the receiver without consent.
- A change to the messages must be written in [PROTOCOL.md](PROTOCOL.md).
- For security bugs follow [SECURITY.md](SECURITY.md).

## Italiano

Serve Node.js 20 o successivo: `npm run check`, `npm test`, `npm run dev`. Niente da compilare, si modificano i file in `public/` e
`server/`. File, nomi e testi non devono mai arrivare al server, e non si aggiungono server STUN o TURN.
