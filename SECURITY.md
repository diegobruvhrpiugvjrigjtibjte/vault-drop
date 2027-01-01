# Security

([Italiano](#italiano))

## How the project works

Two browsers exchange files over a WebRTC data channel, on the local network. A small server introduces them.

- **What the server sees**: the public address (turned at once into a hash, used to put devices of the same network together and to
  limit abuse), a random number for each visit, the six-character code if it is used, and the technical lines of WebRTC. These
  lines may contain local addresses, normally hidden by the browser. Nothing is written to disk or to logs by our program.
- **What it never receives**: files, names of files, texts, the name chosen by the person, the secret in the QR code.
- **A dishonest server** could try to put itself between two devices. This is why there is a second layer of encryption with its own
  keys and six digits: if the digits are the same on both screens, nobody is in the middle. With the QR code or the link the
  check is automatic. **Without one of these checks you trust our server to introduce the right device.**
- **The page itself** comes from our server, like every web application. The code is here so that it can be compared.
- **Consent**: nothing is received before the person accepts, unless they turned on automatic acceptance for verified devices.
- **Paths and names** received are cleaned: they cannot leave the chosen folder. Names and texts are shown as text, never as HTML.
- **Integrity**: every message has its place and its tag; a message changed, repeated, lost or moved stops the line. The SHA-256 of
  every file is compared at the end.
- **People on the same network** can see the name and the colour you have chosen while you are visible.

Reading or changing a transfer from the network or from the server without the digits changing, writing outside the chosen folder,
code from a received item that runs in the page, or a file accepted with a wrong SHA-256 are all security bugs.

## Reporting a vulnerability

Do not publish details or real files in an issue. Use **Security → Report a vulnerability** in this GitHub repository, or write to
info@vaultsemplice.com with the version, the browser, the steps to reproduce and the expected impact.

## Italiano

I file passano direttamente da un browser all'altro sulla rete locale. Il server li fa solo incontrare e non riceve file, nomi,
testi o il segreto del codice QR. Un server disonesto potrebbe mettersi in mezzo: per questo c'è un secondo strato di cifratura con
sei cifre da confrontare, automatico con il codice QR. Senza questo controllo ci si fida del server per la presentazione.

Per una vulnerabilità non pubblicare dettagli né file veri in una issue: usa **Security → Report a vulnerability** del repository
oppure scrivi a info@vaultsemplice.com con versione, browser, passaggi per riprodurre e impatto.
