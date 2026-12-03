---
title: "Domande Frequenti"
type: manual
tags: [user-manual]
---

# Domande Frequenti (FAQ)

### Posso usare un ESP32 normale o un ESP8266?
**No.** ESP32-NUT richiede un chip con controller USB host: funziona sulle schede **ESP32-S3** (Arduino Nano ESP32 compresa) e sulle schede **ESP32-P4** supportate. Le schede ESP32 standard, ESP32-C3 ed ESP8266 non possono parlare con l'UPS.

### Posso collegare ESP32-NUT con un cavo Ethernet?
**Sì.** Con una scheda ESP32-P4 come la Waveshare ESP32-P4-ETH, o con un ESP32-S3 e un modulo W5500 (o una scheda che lo ha integrato, come la Waveshare ESP32-S3-ETH), anche con PoE. Con il W5500 in modalità Automatic la scheda passa da sola tra cavo e Wi-Fi. Vedi [Requisiti Hardware](hardware.md).

### Devo saldare?
Su una scheda ESP32-S3 generica con due porte USB-C, quasi sempre **sì**: unisci le due piazzole `USB-OTG` sul retro perché la scheda possa alimentare l'interfaccia dell'UPS. Le schede ESP32-P4 e l'Arduino Nano ESP32 non richiedono saldature.

### Quale immagine ESP32-P4 mi serve?
Dipende dalla revisione del chip: **v3.1 o successive** per le schede attuali, **prima della v3** per le prime schede v1.x. Esegui `esptool chip-id` per saperlo. Un'immagine sbagliata viene semplicemente rifiutata, quindi puoi installare l'altra. Vedi [Revisione del chip](hardware.md#revisione-del-chip-due-immagini).

### Perché il captive portal non si apre da solo?
Alcuni telefoni e sistemi operativi non aprono i captive portal in automatico. Collegati alla rete `NUT_ESP32_Config`, ignora l'avviso "nessuna connessione a Internet", apri un browser e vai su `http://192.168.4.1`.

### Come cambio la rete Wi-Fi?
Dalla pagina **Network** mentre la scheda è sulla tua rete, oppure, se non riesce più a collegarsi, dall'access point di configurazione dopo un doppio reset (togli l'alimentazione entro 3 secondi dall'accensione, poi ridalla). Vedi [Configurazione Iniziale](configuration.md).

### Il login web e le credenziali NUT sono le stesse?
**No.** Il login web protegge l'interfaccia web (pagina **Web Login**). Le credenziali NUT servono ai client NUT per comandi e impostazioni (pagina **NUT Server**). Cambiarne una non cambia l'altra.

### Home Assistant legge l'UPS ma non esegue i comandi. Perché?
Comandi e modifiche delle impostazioni richiedono le credenziali NUT. Senza username e password NUT sulla scheda, i client NUT possono solo leggere i dati e ricevono `ERR ACCESS-DENIED` per i comandi. Impostale nella pagina **NUT Server** e le stesse nell'integrazione NUT.

### I miei dati restano privati?
La scheda non invia nulla su Internet, a parte le richieste dell'ora NTP (che puoi disattivare in **Board Settings → Time**) e le righe syslog verso il server che scegli. Il controllo degli aggiornamenti gira nel browser, non sulla scheda: quando apri l'interfaccia web, il browser chiede a `api.github.com` l'ultima release, al massimo una volta ogni 6 ore (**Board Settings → Firmware updates** lo disattiva). L'interfaccia web usa HTTP semplice, quindi usala su una rete fidata.

### Come aggiorno il firmware?
Nella pagina **Firmware OTA**: **Install vX.Y.Z** installa l'ultima release con un clic, oppure carica lo zip o il `-ota.bin` della tua scheda. Vedi [Aggiornare il Firmware](installation.md#aggiornare-il-firmware-ota).

### Quanti client NUT possono collegarsi?
Fino a 8 contemporaneamente.

### La scheda può spegnere l'UPS senza un client NUT?
**Sì.** Attiva **Board Settings → Automatic shutdown**: a batteria scarica la scheda invia da sola `shutdown.default` all'UPS. Vedi [Automatic shutdown](web-interface.md#automatic-shutdown).

### Il mio UPS riporta un modello sbagliato o non ha la data della batteria. Posso correggerlo?
**Sì, per i client NUT.** Aggiungi una [variabile personalizzata](web-interface.md#custom-variables) nella pagina **NUT Server**, per esempio `ups.model` o `battery.date`.

### Il mio UPS non mostra la potenza in watt. La scheda può calcolarla?
**Sì, come stima.** Aggiungi tra le variabili personalizzate la potenza scritta sull'etichetta, come `ups.realpower.nominal` (W) o `ups.power.nominal` (VA): la scheda pubblica `ups.realpower` a partire dal carico. Vedi [Potenza reale dalla targa](web-interface.md#potenza-reale-dalla-targa).

### Il mio UPS usa il protocollo Megatec/Q1. Funziona?
**Spesso sì.** Sono supportati gli UPS Q\* che NUT gestisce con `nutdrv_qx` e il sottodriver USB `krauler`, `fabula`, `hunnox` o `cypress`, per esempio molti UPS con ID USB `0001:0000` o `0665:5161`. Vedi [L'UPS](hardware.md#lups).

### Perdo le impostazioni quando aggiorno?
**No.** Gli aggiornamenti OTA conservano tutte le impostazioni. Con il web installer, lascia **"Erase device"** non spuntato per conservarle.

### Il mio UPS ha una porta RJ45 o RJ11 sul retro. Posso usarla?
**No.** Quelle porte proteggono linee telefoniche o di rete, o usano protocolli seriali. ESP32-NUT ha bisogno della **porta USB** dell'UPS (di solito di tipo B, quella quadrata delle stampanti).
