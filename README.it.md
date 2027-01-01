# Vault Drop

[English](README.md) · [Italiano](README.it.md)

Invia file e cartelle direttamente da un dispositivo all'altro sullo stesso Wi-Fi. I dispositivi appaiono come bolle: lascia cadere un
file su una e ci arriva, cifrato, senza caricarlo e senza account. Funziona nel browser ed è gratuito.

**App:** https://drop.vaultsemplice.com/

![Quattro bolle con i nomi dei dispositivi vicini, e la tua in basso](public/img/drop-light.webp)

![Un file trascinato verso una bolla](docs/drag.webp)

## Download

- [Ultima versione](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/latest): uno zip del sito pronto da servire e del suo server, con il suo SHA-256
- SHA-256 della 1.0.0: `5b6d5f4b49cdf84c2588ee99c7748c8c5146bd7d7271ed38bd0039b68af47742`
- [Analisi VirusTotal](https://www.virustotal.com/gui/file/5b6d5f4b49cdf84c2588ee99c7748c8c5146bd7d7271ed38bd0039b68af47742)
- [Guida con PDF, in cinque lingue](https://documentation.vaultsemplice.com/?guide=drop)

## Cosa fa

- File, cartelle intere, testi e link, a un dispositivo o a tutti
- Codice QR, link o codice di sei caratteri quando i dispositivi non si vedono
- WebRTC diretto con un **secondo strato end-to-end** (ML-KEM-1024 e X25519, AES-256-GCM) e sei cifre per controllare chi c'è; con il
  codice QR il controllo è automatico
- **Tre modi di inviare**: diretto, chiuso in un `.vault` con password, o in un `.vault` fatto solo per l'altro dispositivo
- Chiedere un file, ricevere solo file `.vault`, usare la propria chiave pubblica di Vault Semplice
- Avanzamento, velocità, tempo rimanente, pausa, interruzione; il trasferimento riprende dopo una caduta
- SHA-256 di ogni file, luogo e data tolti dalle foto su richiesta
- Direttamente in una cartella con Chrome ed Edge su computer, così i file grandi non restano in memoria
- Nome e colore, modalità invisibile, dispositivi verificati e bloccati
- «Condividi» dalle altre app Android dopo averlo installato, inglese e italiano, chiaro e scuro

## Cosa fa il server

`server/index.js` fa solo incontrare due browser. Non riceve mai file, nomi dei file, testi o il nome che hai scelto, e non ci sono
server di passaggio: se i due dispositivi non si raggiungono, il trasferimento non parte. I dettagli sono in [SECURITY.md](SECURITY.md).

## Limiti

- Solo sulla stessa rete locale. Le reti per ospiti, le VPN e alcuni uffici tengono separati i dispositivi
- Internet serve per aprire la pagina e far incontrare i dispositivi
- Le due pagine devono restare aperte
- Un `.vault` può contenere fino a 400 MB per trasferimento. L'invio diretto non ha un limite messo da noi, ma senza una cartella il
  browser tiene i file finché non vengono salvati
- Provato in Chrome su un computer, fra due browser separati sulla stessa macchina, dove 63 MB hanno richiesto circa 10–14 secondi su un
  vecchio Intel i5. **Non ancora provato fra dispositivi veri, su telefoni, in Firefox e in Safari**

## Provarlo in locale

```bash
npm run check   # esistono tutti i file caricati dalle pagine, nessun dato privato
npm test        # chiavi, messaggi alterati, percorsi, zip, foto, trasferimenti, cadute, regole del server
npm run dev     # il sito e il suo server su questo computer, con wrangler (scaricato da npx)
```

Node.js 20 o successivo. Niente da compilare. La struttura delle cartelle è nel [README inglese](README.md#structure), il protocollo in
[PROTOCOL.md](PROTOCOL.md) (in inglese).

## Licenza

Copyright 2027 Diego Lacarbonara. Il codice è pubblico ma non è open source: è distribuito con la [PolyForm Noncommercial License 1.0.0](LICENSE), come Vault Semplice, con [permessi aggiuntivi](PERMISSIONS.md). Il sito drop.vaultsemplice.com è gratuito per tutti, anche per lavoro, e i tuoi file sono tuoi. Chiunque può leggere e provare il codice. Per mettere il codice in un prodotto o servizio che fa guadagnare serve una [licenza commerciale](COMMERCIAL.md).

Fa parte dei progetti di [Vault Semplice](https://vaultsemplice.com/progetti).
