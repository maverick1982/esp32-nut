---
title: "Installazione"
type: manual
tags: [user-manual]
---

# Installazione del Firmware

Ci sono tre modi per installare ESP32-NUT: il web installer (consigliato), lo zip della release con `esptool`, o la compilazione dai sorgenti con PlatformIO. Gli aggiornamenti successivi si installano via rete dall'interfaccia web (OTA).

## Metodo A: Web Installer (Consigliato)

Nessun programma da installare: è il browser a scrivere il firmware sulla scheda.

> [!IMPORTANT]
> Il web installer richiede un browser basato su Chromium (**Google Chrome, Microsoft Edge, Brave**). Firefox e Safari non supportano la Web Serial API che usa.

1. Collega la scheda al computer con un cavo dati: la porta `COM` (o `UART`) su un ESP32-S3, la porta USB-C su un ESP32-P4 o su un'Arduino Nano ESP32.
2. **Solo Arduino Nano ESP32:** mettila in modalità download collegando **B1 a GND** mentre la resetti.
3. Apri il [**Web Installer di ESP32-NUT**](https://maverick1982.github.io/esp32-nut/).
4. Premi il pulsante della tua scheda:
   - il pulsante delle schede **ESP32-S3** generiche (Waveshare ESP32-S3-ETH compresa);
   - il pulsante dell'**Arduino Nano ESP32**;
   - per un **ESP32-P4**, il pulsante della revisione del tuo chip, **v3.1 o successive** o **prima della v3** (vedi [Revisione del chip](hardware.md#revisione-del-chip-due-immagini)).
5. Scegli la porta seriale della scheda (spesso chiamata "USB to UART Bridge", "USB Serial" o "USB JTAG/serial debug unit").
6. Quando l'installer chiede **"Do you want to erase the device before installing?"**:
   - lascia **"Erase device"** non spuntato per conservare le impostazioni di rete, NUT e login web di una scheda che usa già ESP32-NUT;
   - spuntalo per un'installazione pulita. La scheda riparte come al primo avvio (sulle schede con Wi-Fi, come access point di configurazione `NUT_ESP32_Config`).
7. Attendi la fine dell'installazione: la scheda si riavvia da sola.

L'installer installa sempre l'ultima release.

Se l'installer trova la scheda ma si ferma con **"Failed to initialize"**, la scheda non è entrata da sola in modalità download. Tieni premuto il pulsante **BOOT** mentre fai clic su **Install** (o mentre colleghi il cavo USB) e rilascialo quando l'installer si collega. Se non basta, scrivi lo zip della release con esptool (Metodo B).

## Metodo B: Zip della Release ed esptool

Ogni [release](https://github.com/maverick1982/esp32-nut/releases) ha uno zip per scheda:

| Zip | Scheda |
| :--- | :--- |
| `esp32-nut-vX.Y.Z.zip` | ESP32-S3 |
| `esp32-nut-vX.Y.Z-arduino-nano-esp32.zip` | Arduino Nano ESP32 |
| `esp32-nut-vX.Y.Z-esp32-p4-eth.zip` | ESP32-P4 v3.1 o successive |
| `esp32-nut-vX.Y.Z-esp32-p4-eth-v1.zip` | ESP32-P4 prima della v3 |

Dentro, `firmware.factory.bin` è l'immagine completa da scrivere all'indirizzo `0x0`:

```bash
esptool write-flash 0x0 firmware.factory.bin
```

Con esptool v4 il comando è `esptool.py write_flash 0x0 firmware.factory.bin`. Il file `README.txt` nello zip spiega gli altri file.

Accanto a ogni zip, la release ha anche un file `-ota.bin` per scheda (per esempio `esp32-nut-vX.Y.Z-ota.bin` per l'ESP32-S3). È lo stesso `firmware.bin` contenuto nello zip, pronto per un aggiornamento OTA.

## Metodo C: Compilazione con PlatformIO (Avanzato)

Per modificare il codice o provare un branch di sviluppo:

1. Installa [Visual Studio Code](https://code.visualstudio.com/) con l'estensione **PlatformIO IDE**, e Git.
2. Clona il repository:
   ```bash
   git clone https://github.com/maverick1982/esp32-nut.git
   ```
3. Apri la cartella `esp32-nut` in Visual Studio Code. PlatformIO scarica la toolchain e le librerie.
4. Scegli l'ambiente della tua scheda:
   - `esp32-s3-standard` (ESP32-S3);
   - `arduino-nano-esp32` (Arduino Nano ESP32);
   - `esp32-p4-eth` (ESP32-P4 v3.1 o successive);
   - `esp32-p4-eth-v1` (ESP32-P4 prima della v3).
5. Collega la scheda e premi **Upload**. L'interfaccia web è inclusa nel firmware, quindi non c'è un'immagine del file system da caricare a parte.

Per la Nano entra prima in modalità download (B1 a GND durante il reset) e carica l'immagine completa: il normale caricamento DFU di Arduino non è supportato da questo firmware.

## Aggiornare il Firmware (OTA)

Quando la scheda usa già ESP32-NUT, la aggiorni dal browser. Le impostazioni vengono conservate.

### Sapere quando esce una nuova release

Con **Board Settings → Firmware updates → Check for updates when the Web UI opens** attivo (il default), quando apri l'interfaccia web il browser chiede a GitHub l'ultima release, al massimo una volta ogni 6 ore, e l'interfaccia mostra un avviso quando c'è una versione più recente (`Firmware vX.Y.Z is available. Open Firmware OTA to download it.`). La scheda non si collega mai a Internet per gli aggiornamenti: il controllo funziona ogni volta che il browser ha accesso a Internet, anche se la scheda non ce l'ha.

### Installare dalla pagina Firmware OTA

Apri **Firmware OTA** nella barra laterale. La pagina mostra la versione installata (**Installed**), l'ultima release (**Latest release**), l'ora dell'ultimo controllo (**Last check**) e un pulsante **Check now**. Quando c'è una release più recente:

- **Install vX.Y.Z** scarica il firmware della tua scheda dal sito del web installer e lo carica sulla scheda, con un clic. La scheda si riavvia con la nuova versione in circa 30 secondi. Se il file scaricato non ha la dimensione del file della release, non viene caricato nulla e la pagina rimanda al link di download.
- **Download** salva il `-ota.bin` della tua scheda, da caricare a mano.

Le pre-release hanno solo il link di download.

### Caricare un file

1. Scarica lo zip della tua scheda, o il suo `-ota.bin`, dalla pagina delle [release](https://github.com/maverick1982/esp32-nut/releases).
2. Nella pagina **Firmware OTA**, trascina il file nell'area di caricamento, o fai clic per sceglierlo. La pagina accetta lo zip, il `-ota.bin` o il `firmware.bin` contenuto nello zip.
3. Attendi il caricamento: la scheda si riavvia con la nuova versione.

---

Prossimo passo: la [Configurazione Iniziale](configuration.md).
