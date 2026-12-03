---
title: "Introduzione"
type: manual
tags: [user-manual]
---

# Introduzione

Benvenuto nel Manuale Utente di ESP32-NUT. Spiega come scegliere l'hardware, installare il firmware, configurare la scheda e collegarle i tuoi client NUT. Descrive il firmware v1.19.0 e le modifiche già unite per la prossima release.

## Cos'è ESP32-NUT?

ESP32-NUT è un firmware open source che trasforma un UPS USB in un UPS di rete. La scheda fa da host USB per l'UPS, ne legge i dati e li pubblica sulla tua rete locale con il protocollo standard Network UPS Tools (NUT), sulla porta 3493. Home Assistant, Synology, TrueNAS, PeaNUT, `upsmon` e qualsiasi altro client NUT possono usarla come se fosse un server NUT su un PC, senza un Raspberry Pi o un computer sempre acceso accanto all'UPS.

Funziona su queste schede:

- schede di sviluppo **ESP32-S3**, collegate in **Wi-Fi**, o in **Ethernet** con un modulo W5500 (PoE sulle schede che lo hanno);
- l'**Arduino Nano ESP32** (un ESP32-S3), in Wi-Fi o con un modulo W5500;
- schede **ESP32-P4** con porta **Ethernet** (PoE sulle schede che lo hanno).

## Funzionalità Principali

- 🔌 **Host USB per l'UPS:** legge i dati standard USB HID Power Device, con driver specifici per Eaton/MGE, APC, CyberPower, Powercom, Belkin/Liebert/Vertiv e altri, e un driver generico per gli altri.
- 🔁 **UPS Megatec/Q1:** funzionano anche alcuni UPS che NUT gestisce con `nutdrv_qx` invece di `usbhid-ups`, con gli stessi protocolli di NUT.
- 🔗 **Server NUT integrato:** protocollo NUT standard sulla porta 3493, fino a 8 client contemporanei, con gli stessi nomi di variabile dei driver di NUT.
- ⚡ **Comandi e impostazioni dell'UPS:** test della batteria, cicalino, comandi di carico e spegnimento, e i parametri scrivibili dell'UPS, dall'interfaccia web o con `upscmd` e `upsrw`.
- 🏷️ **Variabili NUT personalizzate:** sostituisci un valore sbagliato o aggiungine uno mancante per i client NUT, come `override.*` nel file `ups.conf` di NUT, e `ignorelb` per gli UPS con un segnale di batteria scarica poco affidabile.
- 🔋 **Spegnimento automatico:** la scheda può spegnere da sola l'UPS a batteria scarica, anche senza client NUT collegati.
- 🖥️ **Interfaccia web con login:** dati in tempo reale, comandi, impostazioni, rete, log e aggiornamenti del firmware, protetti da nome utente e password.
- 🌐 **Rete:** Wi-Fi con access point di configurazione, Ethernet sull'ESP32-P4, o un modulo W5500 sull'ESP32-S3 che passa da solo tra cavo e Wi-Fi, con un nome host a tua scelta.
- 📜 **Log e diagnostica:** System Log nel browser, syslog remoto, ora di rete (anche dal router), uptime e ora della scheda nella barra laterale, ed export della diagnostica USB per le segnalazioni.
- 🔄 **Aggiornamenti del firmware:** l'interfaccia web ti avvisa quando esce una nuova release e la installa con un clic, oppure carichi tu il file.
- 💡 **LED di stato** sulle schede ESP32-S3 che ne hanno uno.

## A Chi è Rivolto

- **Utenti smart home** che vogliono un UPS remoto in Home Assistant quando l'UPS è lontano dal server.
- **Utenti homelab** che vogliono monitorare via rete carico, batteria ed eventi di alimentazione di uno o più UPS con un hardware minimo.

## Come Usare Questo Manuale

La prima volta segui i capitoli in ordine:

1. **[Requisiti Hardware](hardware.md):** la scheda, i cavi e l'UPS.
2. **[Installazione](installation.md):** installa il firmware e tienilo aggiornato.
3. **[Configurazione Iniziale](configuration.md):** collega la scheda alla tua rete e proteggi l'interfaccia web.
4. **[Interfaccia Web](web-interface.md):** a cosa serve ogni pagina.
5. **[Integrazione Client](integration.md):** aggiungi l'UPS a Home Assistant, a un NAS o a un client Linux.

I capitoli **[LED di Stato](status-led.md)**, **[Risoluzione Problemi](troubleshooting.md)** e **[FAQ](faq.md)** aiutano quando qualcosa non funziona come previsto.

## Link Utili

- [Repository GitHub](https://github.com/maverick1982/esp32-nut): codice sorgente, release e l'elenco completo degli UPS provati.
- [Web Installer](https://maverick1982.github.io/esp32-nut/): installa il firmware dal browser.
- [Issue Tracker](https://github.com/maverick1982/esp32-nut/issues): segnala un bug, chiedi una funzionalità o invia un report di compatibilità di un UPS.
