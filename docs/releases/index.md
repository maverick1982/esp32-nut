---
type: reference
title: "Release Notes"
description: "Come scrivere le release notes di esp32-nut: template, regole e fonti da cui ricavarle. Pensato anche per gli agenti AI."
tags: [index, release, release-notes]
---

# Release Notes

Questa directory contiene il [template](template.md) delle release notes e, una per release, le note già scritte (`vX.Y.Z.md`).

## Come nasce una release

Il tag e le note sono indipendenti: si può taggare qualunque commit in qualunque momento, e le note si possono scrivere prima, dopo o mai.

1. Il push di un tag `vX.Y.Z` avvia `.github/workflows/release.yml`: build delle tre immagini (ESP32-S3, ESP32-P4 v3.1+, ESP32-P4 pre-v3), uno zip per scheda preparato da `scripts/release_package.py` più il suo `firmware.bin` da solo come `esp32-nut-vX.Y.Z<suffisso>-ota.bin` (lo scarica l'aggiornamento online dalla web UI, #146), release su GitHub e aggiornamento del web installer. Il nome del tag diventa `FIRMWARE_VERSION`. Per provare la pipeline senza pubblicare: *Actions → Release → Run workflow* con `dry_run` (attivo di default) produce solo gli artifact.
2. Testo della release:
   - se il commit taggato contiene `docs/releases/vX.Y.Z.md`, il testo della release è quel file;
   - altrimenti GitHub genera le note dalle PR unite dal tag precedente ("What's Changed" + "Full Changelog"), come prima.
3. Quando un file `docs/releases/vX.Y.Z.md` viene aggiunto o modificato su `main`, `.github/workflows/release-notes.yml` sostituisce il testo della release `vX.Y.Z` già pubblicata. Vale anche per correggere le note in seguito e per le release vecchie. Se la release non esiste ancora il file viene ignorato: lo userà `release.yml` al push del tag.
4. Da *Actions → Release notes → Run workflow* si può riapplicare a mano il file di un tag.

In entrambi i workflow `scripts/release_notes.py` toglie il frontmatter OKF: il file resta una pagina di `docs/`, la release mostra solo le note.

Il file sostituisce **tutto** il testo della release: niente "What's Changed" automatico. Per questo il template ha le sezioni *Thanks* e *Full Changelog*.

## Regole

- **Lingua: inglese**, come i commit, le PR e il README. Il resto di `docs/` è in italiano, ma le release notes le leggono utenti di tutto il mondo.
- **Parti dai commit, non dalle PR.** Usa `git log --oneline vPRECEDENTE..vX.Y.Z` (o `..HEAD` prima del tag): così compaiono anche i commit pushati direttamente su `main` senza PR.
- **Non elencare commit o PR uno per uno**: raggruppa per effetto visibile. Il dettaglio è nel link *Full Changelog*.
- **Scrivi per l'utente, non per lo sviluppatore.** Descrivi il sintomo che vedeva e i modelli di UPS coinvolti (marca, modello, VID:PID quando serve), non la funzione modificata. Esempio: "Powercom SPD-750U: no more disconnects during the full poll", non "stepSpacingMs() hook at 800 ms".
- **Cita l'issue** (`#36`) per ogni voce che ne ha una.
- **"Upgrade notes" è obbligatoria quando serve.** Ci va tutto quello che cambia per chi aggiorna: token `ups.status` diversi, variabili NUT rinominate o rimosse, impostazioni da rifare, casi in cui l'OTA non basta e serve il web installer (come per la v1.6, che ha aggiunto la partizione `coredump`). Se non c'è niente, elimina la sezione.
- **Due firmware diversi.** "ESP32-NUT firmware" è il nostro; `ups.firmware` è quello dell'UPS. Non confonderli: in passato gli utenti li hanno scambiati.
- **Ringrazia** chi ha segnalato, chi ha provato le build di test sul proprio UPS e **sempre** chi ha contribuito con una PR, con il suo handle GitHub: senza "What's Changed" è l'unico credito che riceve.
- **Elimina le sezioni vuote** e i segnaposto `[...]`.
- **Senza file di note** la release usa i titoli delle PR così come sono: se una PR è stata rielaborata e il titolo descrive la versione vecchia, rinominala prima del tag.

## Numero di versione

[Semantic Versioning](https://semver.org/):

- **patch** (`v1.6.1` → `v1.6.2`): solo correzioni;
- **minor** (`v1.6.x` → `v1.7.0`): nuove funzioni o nuovi UPS supportati, senza rotture;
- **major** (`v1.x` → `v2.0.0`): cambi incompatibili per client NUT o configurazione.

## Procedura per un agente AI

1. `git describe --tags --abbrev=0` per trovare l'ultimo tag, poi `git log --oneline <tag>..HEAD`.
2. Per ogni commit leggi il messaggio e, se serve, il diff e l'issue collegata (`docs/tracking/issues/`, se presente, o GitHub).
3. Copia [template.md](template.md) in `vX.Y.Z.md`, aggiorna il frontmatter (`type: reference`), compila le sezioni seguendo le regole sopra, togli il commento iniziale e le sezioni vuote. Verifica il risultato con `python scripts/release_notes.py docs/releases/vX.Y.Z.md`.
4. Aggiungi la riga della release nell'elenco qui sotto.
5. Proponi il testo al maintainer: non committare su `main`, non creare tag e non modificare release senza la sua conferma esplicita. Un commit su `main` di un file di note **aggiorna subito** la release pubblicata.

## Release

<!-- Una riga per ogni vX.Y.Z.md, dalla più recente. -->
- [v1.25.0](v1.25.0.md) - LED di stato guidato dall'UPS e personalizzabile (PR #178, #162, #130), pin del LED impostabile dalla web UI sulle schede ESP32-S3 (US-180, #225), numero di serie dell'UPS oscurato nell'export USB Diagnostics (US-181, #225), rinuncia alla rimozione delle entità di Home Assistant con il broker MQTT irraggiungibile (US-174, #69), Eaton Ellipse PRO 1600 nel README (#225).
- [v1.24.0](v1.24.0.md) - System Log, stato dell'UPS e discovery di Home Assistant via MQTT (US-168, US-169, US-170, #69), report descriptor fino a 6144 byte per l'Eaton 5PX (US-172, #212), annullamento su EP0 anche per gli UPS Q* krauler MEC0002 (#217), nome dell'access point diverso per ogni scheda (US-173), Salicru SPS SOHO+ 400 nel README (#221).
- [v1.23.0](v1.23.0.md) - Protocollo voltronic sugli UPS USB seriali come l'APC SRV2KI-E (PR #168, #161), protocollo Voltronic-QS-Hex per INNO TECH 0665:5161 (PR #169), descriptor completo dell'EcoFlow River 3 Plus (US-166, #195), Hunnox 0.03 di nuovo riconosciuto (#202), JSON valido in /api/ups-vars (#180), W5500 sui pin del LED per la LilyGO T-ETH-Elite (US-171, #200), menu hamburger su smartphone (US-167), tempo di riconoscimento Q* nel System Log.
- [v1.22.0](v1.22.0.md) - Riavvio continuo delle APC Back-UPS CS risolto (US-161, #188), System Log continuo con data e download .log, riga di stato dell'UPS solo ai cambi, righe WARN di blackout e ritorno rete, righe di diagnostica solo quando servono (US-128, US-129, US-130, US-165), GET TYPE, GET DESC e LIST VAR come upsd (US-071), interruttore NTP da DHCP disattivato con l'IP statico (US-164, #191), CyberPower CP900EPFCLCD nel README (#192).
- [v1.21.0](v1.21.0.md) - IP statico dalla pagina Network per Wi-Fi ed Ethernet, con recupero col doppio reset (US-162, US-163, #170), temperatura del chip nelle diagnostiche e nella barra di stato (PR #177), allocazioni fallite e cifre della heap nelle diagnostiche e nell'export USB (US-156), test nativi su Linux, macOS e Windows e nut_repo scaricato in automatico (PR #185, US-160).
- [v1.20.0](v1.20.0.md) - Tensione per cella e valori della batteria dalle variabili personalizzate per gli UPS Q* (US-153, #165, #184), ignorelb nella pagina NUT Server (US-158, #159), UPS staccati e ricollegati senza riavvio con gli ultimi valori serviti durante un distacco breve (US-140, #36, #163), trasferimento EP0 bloccato annullato prima del ciclo della porta (US-157, #78, #120), niente panic quando lo spegnimento della porta USB viene rifiutato (US-159, #120), installazione con un clic da GitHub Pages (PR #174, #146), ora della scheda nella barra laterale (PR #176, #162), -- al posto di 0 per la carica sconosciuta (PR #175), Waveshare ESP32-P4-NANO provata (#119).
- [v1.19.0](v1.19.0.md) - Driver Belkin/Liebert da belkin-hid.c e crash del Vertiv Edge 750 risolto (PR #160), controllo aggiornamenti dal browser senza TLS sulla scheda e senza installazione online (US-155, #146), memoria libera recuperata (US-150, US-151, US-152, US-154), UPS USB seriali riconosciuti senza protocollo come l'APC SRV2KI-E (ADR 0014, PR #166, #161), "Remember me" rinnovato a ogni visita e link "Forgot your password?" (US-148, US-149, #131), indietro/avanti del browser tra le tab (US-147), Wi-Fi sull'AP più forte (PR #172), Powerwalker VI 600 SW nel README (#159).
- [v1.18.0](v1.18.0.md) - Supporto Arduino Nano ESP32 (PR #149), variabili NUT personalizzate nella pagina UPS Telemetry (US-144, #143), server NTP dal DHCP con l'option 42 (US-145, #135), ups.realpower stimata da una potenza nominale impostata come variabile personalizzata (US-146, #128), buchi nel recupero USB e poll rilassato sugli APC Smart-UPS (#78, #120), Open NUT Server con maiuscole diverse, Cleanline Evolution 1000 nel README (#154, #152).
- [v1.17.0](v1.17.0.md) - Controllo e installazione online degli aggiornamenti da GitHub con asset -ota.bin (#146, PR #147, PR #148), impostazioni del server NUT applicate senza riavvio (US-124), credenziali NUT facoltative e NUT in sola lettura senza di esse (US-125), uptime nella barra laterale e riavvio della scheda da Board Settings (US-142, #129, #133), tabelle HID allineate a NUT 1c4ab78 (US-143), web installer su ESP Web Tools 10.5.2 per le ESP32-P4 v3.1+ (#136), produttore nella barra laterale per gli UPS senza modello (#12), trasporto USB cypress per gli UPS Q* 0665:5161 (US-141, #150, #12, #152).
- [v1.16.0](v1.16.0.md) - Supporto UPS Q* (Megatec/Q1, nutdrv_qx) con trasporti krauler, fabula e hunnox, protocolli megatec, megatec/old, mustek, zinto, hunnox, innovatae e q1, impostazioni protocol e novendor in Board Settings (ADR 0013, US-131…US-138, #91, #28); riavvio dei Back-UPS BX bloccati dopo un ciclo della porta USB (#138); connettore J3 della ESP32-P4-ETH nel README (#140).
- [v1.15.0](v1.15.0.md) - Ethernet W5500 sull'ESP32-S3 con pin dell'utente e scelta Automatic / Ethernet / Wi-Fi, stesso MAC su cavo e Wi-Fi (US-126, US-127, #64), ciclo della porta USB anche dopo un avvio non automatico (US-139, #78), log di avvio più chiaro senza cavo Ethernet e su NVS vuota (#136).
- [v1.14.0](v1.14.0.md) - Variabili NUT personalizzate (US-115, #37, #44), log remoto syslog (US-116, #69), ora NTP e fuso orario (US-117, US-118), ciclo della porta USB al posto del riavvio (US-121, #78; US-122, #120), watchdog INPUT solo per valori non letti dal poll (US-123, #111), poll completo ridotto ed export diagnostico completo (US-119, US-120, #123), battery.mfr.date CyberPower (US-111, #108).
- [v1.13.0](v1.13.0.md) - Spegnimento automatico dell'UPS a batteria bassa in Board Settings (US-114, #100), pagina Network con sezioni Wi-Fi ed Ethernet (US-112), nome host configurabile (US-113, #116), nome dei task bloccati dopo un riavvio del watchdog (US-110), CyberPower CP2000EIPFCRM2U e Waveshare ESP32-P4-WIFI6-POE-ETH provati (#108).
- [v1.12.0](v1.12.0.md) - Valori e comandi Eaton, CyberPower, APC, Powercom, EcoFlow, OpenUPS, Legrand e Liebert presi dalle tabelle di NUT (US-073, US-074, US-075, US-076, US-077, US-078, US-106), tabella generica per le altre marche (US-079); `ups.alarm`, `input.transfer.reason` e token di `ups.status` come usbhid-ups, per tutti i driver (US-107); report semi-statici letti all'avvio e dopo SET/INSTCMD (US-072); APC Smart-UPS 5G letti con GET_REPORT come apc-hid (US-108); correzioni dalla prova della rc1 (US-109).
- [v1.11.0](v1.11.0.md) - Supporto ESP32-P4 con Ethernet (#94, #103), tre immagini nella release e nel web installer, modulo per segnalare gli UPS provati (#83), driver separati dal trasporto USB.
- [v1.10.0](v1.10.0.md) - Piattaforma ESP-IDF 5.5, pagina Board Settings (LED di stato e luminosità), export della diagnostica USB a pezzi, profili delle schede e rete come base per ESP32-P4 ed Ethernet (#94).
- [v1.9.0](v1.9.0.md) - Driver Legrand Keor (#90) e Powerwalker/Phoenixtec (#96), variabili CyberPower come cps-hid (#43), APC BGM2200 senza valori a zero e OL DISCHRG (#98), retry del descriptor USB (#97), licenza GPL-3.0-or-later.
- [v1.8.0](v1.8.0.md) - Comandi UPS (upscmd, pagina UPS Commands; #23, #78), parametri UPS (upsrw, pagina UPS Settings; #73), login della Web UI, fino a 8 client NUT (#84), OTA lenta senza riavvii, server NUT allineato a upsd.
- [v1.7.2](v1.7.2.md) - ups.model APC senza firmware e non più troncato, ups.firmware / ups.firmware.aux (#76); APC Back-UPS ES 700G testato (#71).
- [v1.7.1](v1.7.1.md) - Recupero automatico dei blocchi USB degli APC Back-UPS BX (#60), variabili device.*, niente FSD/COMM_LOST in ups.status (#65).
- [v1.7.0](v1.7.0.md) - Supporto EcoFlow (#61), letture Powercom SPD-750U (#36), token ups.status da PresentStatus (#62), battery.voltage.nominal arrotondato (#67).
- [v1.6.1](v1.6.1.md) - Boot loop APC Back-UPS (#55), mappature APC ripristinate (#48).
- [v1.6.0](v1.6.0.md) - Deadlock USB (#47): valori a zero o mancanti, crash e freeze; layer USB irrobustito.
