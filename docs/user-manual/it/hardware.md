---
title: "Requisiti Hardware"
type: manual
tags: [user-manual]
---

# Requisiti Hardware

ESP32-NUT usa il controller USB host integrato in alcuni chip Espressif per parlare con l'UPS. La scelta della scheda è importante.

## Schede Supportate

| Scheda | Rete | LED di stato | Note |
| :--- | :--- | :--- | :--- |
| Scheda di sviluppo **ESP32-S3** (es. ESP32-S3 DevKitC-1 e schede compatibili con due porte USB-C) | Wi-Fi, o Ethernet con un modulo W5500 | Sì (LED RGB sul GPIO 48, se presente) | La configurazione più comune. |
| **Waveshare ESP32-S3-ETH** / **ESP32-S3-POE-ETH** | Ethernet W5500 integrata (PoE con il modulo), o Wi-Fi | Non noto | Usa l'immagine ESP32-S3. Vedi [Ethernet con un modulo W5500](#esp32-s3-ethernet-con-un-modulo-w5500). |
| **Arduino Nano ESP32** | Wi-Fi, o Ethernet con un modulo W5500 | No | Ha la sua immagine. L'UPS va sulla sua porta USB-C. |
| **Waveshare ESP32-P4-ETH** (anche la versione PoE) | Ethernet | No | UPS sul connettore a 4 pin J3. |
| **Waveshare ESP32-P4-WIFI6-POE-ETH** | Ethernet | No | Il suo chip Wi-Fi ESP32-C6 non è usato: la scheda funziona in Ethernet. |
| **Waveshare ESP32-P4-NANO** | Ethernet | No | UPS sulla sua presa USB-A. Anche qui l'ESP32-C6 non è usato. |
| Altre schede ESP32-P4 che seguono il design di riferimento Espressif (PHY IP101) | Ethernet | No | Una scheda cablata in modo diverso ha bisogno di un suo profilo: apri una issue. |

> [!WARNING]
> Le schede ESP32 standard (es. ESP32-WROOM-32), ESP32-C3 ed ESP8266 **non funzionano**: non hanno un controller USB host.

## ESP32-S3: Collegamenti e Alimentazione

Le schede ESP32-S3 generiche con due porte USB-C (marcate `COM`/`UART` e `USB`) richiedono una piccola preparazione, senza fili sui pin GPIO:

1. **Abilita la modalità host (piazzole "USB-OTG"):** sul retro della scheda, unisci con una goccia di stagno le due piazzole marcate `USB-OTG`. Così la porta `USB` riceve i 5 V e può alimentare l'interfaccia USB dell'UPS.
2. **Abilita il LED di stato (piazzole "RGB", opzionale):** se la scheda ha un LED RGB, unisci le piazzole `RGB` per accenderlo.

Poi collega:

- **Alimentazione:** un alimentatore USB da muro alla porta `COM` (o `UART`).
- **UPS:** un adattatore **USB-C OTG** nella porta `USB`, e il cavo USB dell'UPS nell'adattatore.

## Arduino Nano ESP32: Collegamenti e Alimentazione

La Nano ha una sola porta USB-C, e il firmware la dedica all'UPS:

- **UPS:** un **adattatore USB-C OTG** con una presa USB-A per l'UPS e un ingresso USB-C per l'alimentazione. L'UPS ha bisogno della linea a 5 V (VBUS) oltre ai fili dei dati, quindi l'adattatore deve alimentare sia la scheda sia la porta dell'UPS. Provato con un alimentatore Apple USB-A da 5 W e due UPS CyberPower (CP1500PFCLCDa e CP685AVRG). Usa un alimentatore adatto sia alla Nano sia all'UPS.
- **Rete:** Wi-Fi, o un modulo W5500 sui pin liberi D10-D13.
- **Niente porta seriale mentre il firmware gira:** la porta USB-C è occupata dall'UPS. Per la diagnostica usa il System Log nell'interfaccia web, il syslog remoto o i pin UART.
- **Prima installazione e ripristino:** metti la Nano in modalità download collegando **B1 a GND** mentre la resetti (vedi [Installazione](installation.md)).

## ESP32-P4: Collegamenti e Alimentazione

- **UPS:** sulla porta USB 2.0 High-Speed.
  - Sulla **Waveshare ESP32-P4-ETH** è il connettore a 4 pin **J3**. Usa un cavo da JST 1,25 mm 4 pin a presa USB-A con **tutti e quattro i fili**: l'UPS ha bisogno della linea a 5 V per riconoscere l'host, e non compare con i soli GND, D- e D+. La porta USB-C di questa scheda non è una porta host: un adattatore OTG collegato lì non vede mai l'UPS.
  - Sulla **Waveshare ESP32-P4-NANO** è la presa USB-A: collega direttamente il cavo dell'UPS.
- **Rete:** un cavo Ethernet. La scheda riceve l'indirizzo dal router (DHCP). Non c'è Wi-Fi né access point di configurazione.
- **Alimentazione:** dalla porta USB-C della scheda, o dal PoE sulle versioni PoE.

### Revisione del chip: due immagini

L'ESP32-P4 esiste in diverse revisioni del chip, e ognuna richiede la sua immagine del firmware:

| Immagine | Revisione del chip | Prove sull'hardware |
| :--- | :--- | :--- |
| ESP32-P4 v3.1 o successive | v3.1 e successive (produzione attuale) | Provata su una scheda v3.2, con un UPS |
| ESP32-P4 prima della v3 | v1.x (prime schede) | Provata su una scheda v1.3, con un UPS |

Per conoscere la revisione, esegui `esptool chip-id` (`esptool.py chip_id` con esptool v4): l'output dice, per esempio, `Chip is ESP32-P4 (revision v1.3)`. Anche il log seriale di avvio la mostra, come `chip revision: v1.3`. Le revisioni v2.x e v3.0 non sono supportate da nessuna delle due immagini.

Un'immagine per la revisione sbagliata viene rifiutata, dal bootloader in un'installazione completa e dalla scheda in un aggiornamento OTA, quindi puoi semplicemente installare l'altra.

## ESP32-S3: Ethernet con un Modulo W5500

Un ESP32-S3 (Nano ESP32 compresa) può usare l'Ethernet via cavo con un modulo SPI **W5500**: un modulo esterno collegato alla scheda, o una scheda che lo ha integrato. Queste schede non hanno una piedinatura comune, quindi i pin li inserisci sempre tu nella pagina **Network** (vedi [Configurazione Iniziale](configuration.md#esp32-s3-ethernet-via-cavo-con-un-w5500)).

- **Fili:** SCK, MOSI, MISO e CS sono obbligatori; INT e RST sono facoltativi. Alimenta il modulo a 3,3 V e collega GND. Senza INT la scheda interroga il chip a intervalli regolari; senza RST non c'è il reset hardware del modulo.
- **Pin che non si possono usare** (la pagina li rifiuta): GPIO 19-20 (porta USB dell'UPS), 22-25 (assenti sull'ESP32-S3), 26-37 (flash e PSRAM), 43-44 (console seriale), i pin del LED di stato e lo stesso GPIO in due campi.
- **Pin di strapping** (GPIO 0, 3, 45, 46): ammessi con un avviso, perché la scheda può non partire se il modulo ne porta uno alto o basso all'accensione.

Pin noti (verificali sullo schema della tua scheda):

| Scheda | SCK | MOSI | MISO | CS | INT | RST | Porta USB dell'UPS |
| :--- | :-: | :-: | :-: | :-: | :-: | :-: | :--- |
| Modulo esterno su una ESP32-S3 DevKit (provato) | 12 | 11 | 13 | 10 | 9 | 3 | Porta `USB` della DevKit |
| Waveshare ESP32-S3-ETH / ESP32-S3-POE-ETH (provata con il modulo PoE) | 13 | 11 | 12 | 14 | 10 | 9 | USB-C, non documentata come porta host: può servire un adattatore OTG |
| LilyGO T-ETH-Lite S3 | 10 | 12 | 11 | 9 | 13 | 14 | Non nota |

## Hub USB e Prolunghe Attive

Un cavo USB lungo con amplificatore integrato contiene un hub USB.

- **ESP32-P4:** sulla porta High-Speed, un hub high-speed nasconde l'UPS (un dispositivo full-speed): lo stack USB host non raggiunge un dispositivo full-speed dietro un hub high-speed. Usa un cavo passivo, oppure metti un isolatore USB solo full-speed (basato sull'ADuM3160) tra la scheda e il cavo.
- **ESP32-S3:** la sua porta USB è solo full-speed, quindi un cavo del genere dovrebbe funzionare senza isolatore (non provato).

## L'UPS

ESP32-NUT supporta:

- gli UPS che usano la classe standard **USB HID Power Device**, quelli che NUT gestisce con il driver `usbhid-ups`. Sono provati molti modelli di Eaton/MGE, APC, CyberPower, Powercom, Legrand, Powerwalker, Vertiv e altri. Un UPS non riconosciuto usa un driver generico che legge i valori standard.
- gli **UPS Q\*** (famiglia Megatec/Q1), quelli che NUT gestisce con `nutdrv_qx` e il sottodriver USB `krauler`, `fabula`, `hunnox` o `cypress`: gli UPS con ID USB `0001:0000` (Krauler, Fideltronik/MEC LUPUS, Hunnox, …) e quelli con il bridge USB Cypress, come gli UPS Voltronic Power con ID USB `0665:5161` venduti come Legrand KEOR SP, IPPON, Cleanline, Powerwalker e altri marchi.

L'elenco completo dei modelli provati è nel [README](https://github.com/maverick1982/esp32-nut#-supported-ups-devices).

Non ancora supportati:

- gli UPS Q\* con altri adattatori USB (`phoenix`, `ippon`, `sgs`, … in NUT). La scheda li riconosce e l'interfaccia web dice che non sono ancora supportati.
- gli UPS con una porta seriale USB (USB CDC-ACM, o un bridge XR21V1410 come l'APC SRV2KI-E). La scheda li riconosce e l'interfaccia web lo segnala, ma non ci fa ancora girare nessun protocollo.
- gli UPS che hanno solo una porta RS-232 o un cavo seriale RJ45.

L'UPS deve avere una vera porta USB (di solito di tipo B, quella quadrata delle stampanti).

## Case Stampato in 3D (Opzionale)

È disponibile gratuitamente un case compatto per la scheda ESP32-S3:

- [**Printables**](https://www.printables.com/model/1794471-case-esp32-nut-server-bridge)
- [**Thingiverse**](https://www.thingiverse.com/thing:7389257)

I modelli sorgente e i file CAD sono nella cartella [`hardware/case`](https://github.com/maverick1982/esp32-nut/tree/main/hardware/case) del repository.
