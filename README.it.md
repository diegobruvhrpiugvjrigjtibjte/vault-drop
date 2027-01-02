# Vault Drop

[English](README.md) · [Italiano](README.it.md)

Invia file e cartelle direttamente da un dispositivo all'altro sullo stesso Wi-Fi. I dispositivi appaiono come bolle: lascia cadere un
file su una e ci arriva, cifrato, senza caricarlo e senza account. È gratuito e funziona nel browser o come app per Windows, macOS, Linux e Android; i due si parlano fra loro.

**App:** https://drop.vaultsemplice.com/

![Quattro bolle con i nomi dei dispositivi vicini, e la tua in basso](public/img/drop-light.webp)

![Un file trascinato verso una bolla](docs/drag.webp)

| Windows | macOS |
|---|---|
| ![L'app su Windows](docs/windows.webp) | ![L'app su macOS](docs/macos.webp) |

| Linux | Android |
|---|---|
| ![L'app su Linux, tema scuro](docs/linux.webp) | ![L'app su Android](docs/android.webp) |

## Download

| Sistema | Serve | File |
|---|---|---|
| **Windows** | Windows 10 (1809 o successivo) o 11; non serve l'amministratore | [x64](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-windows-x64-setup.exe) · [ARM64](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-windows-arm64-setup.exe) |
| **macOS** | macOS 11 o successivo, Apple silicon e Intel | [.dmg](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-macos-universal.dmg) |
| **Linux x64** | Ubuntu 22.04, Debian 12, Fedora 36 o successivi | [.deb](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-x64.deb) · [.tar.gz](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-x64.tar.gz) |
| **Linux ARM64** | come sopra, Raspberry Pi e altri | [.deb](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-arm64.deb) · [.tar.gz](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-linux-arm64.tar.gz) |
| **Android** | Android 11 o successivo | [.apk](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/download/v1.1.0/Vault-Drop-1.1.0-android.apk) |
| **iPhone, tutti gli altri** | un browser aggiornato | [drop.vaultsemplice.com/app](https://drop.vaultsemplice.com/app/) |

Su macOS e Linux un solo comando scarica l'app, controlla la sua SHA-256 e la installa:

```bash
curl -fsSL https://drop.vaultsemplice.com/install.sh | sh
```

La SHA-256 di ogni file è in `SHA256SUMS.txt` della [versione pubblicata](https://github.com/diegobruvhrpiugvjrigjtibjte/vault-drop/releases/latest), e insieme alle analisi
VirusTotal nella [pagina di download](https://drop.vaultsemplice.com/download/#check). C'è anche uno zip del sito pronto da servire con il suo server.

### Se compare un avviso, o non si avvia

Le app non arrivano da uno store e non hanno un certificato a pagamento, quindi la prima volta il sistema dice che non le conosce.

- **Windows**: se compare «PC protetto da Windows»: Ulteriori informazioni > **Esegui comunque**. Quando il firewall lo chiede, consenti le
  **reti private**, altrimenti non appare nessun dispositivo. Il Controllo intelligente delle app di Windows 11 rifiuta ogni programma non
  firmato: non spegnerlo, usa il browser.
- **macOS**: premi Fine, poi Impostazioni di Sistema > Privacy e sicurezza > **Apri comunque** (macOS 14 o precedente: Control e clic
  sull'app, Apri). Consenti la rete locale, altrimenti non appare nessun dispositivo: Privacy e sicurezza > Rete locale > Vault Drop.
- **Linux**: `sudo apt install ./Vault-Drop-1.1.0-linux-x64.deb`, oppure `./install.sh` nella cartella dell'archivio. Se manca
  `libgtk-3.so.0`: `sudo apt install libgtk-3-0`, `sudo dnf install gtk3` o `sudo pacman -S gtk3`.
- **Android**: consenti l'installazione da questa origine. Se Play Protect non conosce l'app: Ulteriori dettagli > **Installa comunque**.
  Su Samsung spegni Blocco automatico mentre installi.

[Tutti i passi](https://drop.vaultsemplice.com/download/) · [Guida con PDF, in cinque lingue](https://documentation.vaultsemplice.com/?guide=drop)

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
- La pagina o l'app deve restare aperta su tutti e due i dispositivi
- Un `.vault` può contenere fino a 400 MB per trasferimento. L'invio diretto non ha un limite messo da noi, ma senza una cartella il
  browser tiene i file finché non vengono salvati
- Provato in Chrome su un computer, fra due browser separati sulla stessa macchina, dove 63 MB hanno richiesto circa 10–14 secondi su un
  vecchio Intel i5. **Non ancora provato fra dispositivi veri, su telefoni, in Firefox e in Safari**
- Le app sono state provate sulle macchine di GitHub con Windows Server 2025 (x64), Windows 11 (ARM64), macOS 15 e Ubuntu 22.04, su un Mac con processore Intel e su un emulatore con
  Android 16. **Non ancora provate su telefoni veri, su un computer Windows vero né su altri desktop Linux**. Non c'è un'app per iPhone

## Provarlo in locale

```bash
npm run check   # esistono tutti i file caricati dalle pagine, nessun dato privato
npm test        # chiavi, messaggi alterati, percorsi, zip, foto, trasferimenti, cadute, regole del server
npm run dev     # il sito e il suo server su questo computer, con wrangler (scaricato da npx)
```

Node.js 20 o successivo. Il sito non si compila; per compilare le app vedi [apps/README.md](apps/README.md) (in inglese). La struttura delle cartelle è nel [README inglese](README.md#structure), il protocollo in
[PROTOCOL.md](PROTOCOL.md) (in inglese).

## Licenza

Copyright 2027 Diego Lacarbonara. Il codice è pubblico ma non è open source: è distribuito con la [PolyForm Noncommercial License 1.0.0](LICENSE), come Vault Semplice, con [permessi aggiuntivi](PERMISSIONS.md). Il sito drop.vaultsemplice.com è gratuito per tutti, anche per lavoro, e i tuoi file sono tuoi. Chiunque può leggere e provare il codice. Per mettere il codice in un prodotto o servizio che fa guadagnare serve una [licenza commerciale](COMMERCIAL.md).

Fa parte dei progetti di [Vault Semplice](https://vaultsemplice.com/progetti).
