# <img src="docs/images/logo.png" width="40" height="40" align="left" style="margin-right: 15px;"> ESP32 NUT Server Bridge

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)

*🇬🇧 [Read in English](README.md)*

Un firmware open-source per schede ESP32-S3 (Wi-Fi, oppure Ethernet con un modulo W5500) ed ESP32-P4 (Ethernet) che funge da **Server NUT (Network UPS Tools) bridge** standalone. Si connette a un gruppo di continuità (UPS) USB (Eaton, APC, CyberPower, Powercom e altri) tramite USB Host e ne espone i dati sulla rete locale utilizzando il protocollo standard NUT (porta 3493) e un'interfaccia web integrata.

Questo progetto permette di integrare facilmente il tuo UPS (che magari dispone solo della porta USB) in sistemi come Home Assistant, TrueNAS, Synology o qualsiasi altro client NUT senza la necessità di tenere acceso un Raspberry Pi o un PC 24 ore su 24.

**Indice**

- [Funzionalità](#-funzionalità)
- [UPS Supportati](#-ups-supportati)
- [Screenshot](#-screenshot)
- [Requisiti Hardware & Cablaggio](#-requisiti-hardware--cablaggio)
- [Guida all'uso](#-guida-alluso): [Flashing](#1-caricare-il-firmware-flashing) · [Primo Avvio](#2-primo-avvio-e-configurazione) · [Login alla Web UI](#3--login-alla-web-ui) · [Utilizzo](#4-utilizzo-quotidiano) · [Altre Impostazioni](#5-altre-impostazioni)
- [Supporta il Progetto](#-supporta-il-progetto)
- [Licenza](#-licenza)

## 🌟 Funzionalità

- **Supporto USB Host Nativo**: Legge direttamente i dati HID dai dispositivi UPS compatibili via USB (testato con Eaton, APC, CyberPower, Powercom).
- **UPS Megatec/Q1**: Funzionano anche alcuni UPS che NUT gestisce con `nutdrv_qx` invece di `usbhid-ups` (famiglia di protocolli Megatec/Q1), vedi [UPS Q\*](#ups-q-megatecq1-nutdrv_qx).
- **Protocollo Server NUT**: Implementa il protocollo standard NUT, rendendolo immediatamente compatibile con i client NUT esistenti (`upsc`, `upsmon`, Home Assistant, PeaNUT, …), fino a 8 contemporaneamente.
- **Comandi UPS**: Test della batteria e del pannello, beeper, comandi di carico e di spegnimento, dalla Web UI oppure con `upscmd` e Home Assistant, come con il driver `usbhid-ups` di NUT.
- **Parametri UPS**: Modifica dei parametri che l'UPS permette di cambiare (soglie di batteria scarica, punti di intervento, data della batteria, ritardi di spegnimento, …) dalla Web UI oppure con `upsrw`.
- **Variabili NUT personalizzate**: Nella scheda **NUT Server** puoi aggiungere variabili che l'UPS non fornisce (es. `battery.date`) o sostituire un valore sbagliato (es. `ups.model`), come `override.*` in `ups.conf`. Le vedono solo i client NUT; la dashboard continua a mostrare i valori reali dell'UPS, tranne la stima di `ups.realpower` da una potenza nominale impostata da te.
- **Spegnimento automatico**: In **Board Settings** la scheda può inviare da sola `shutdown.default` all'UPS a batteria scarica, anche senza client NUT collegati (per gli UPS che alimentano una TV, un impianto audio o altri dispositivi senza `upsmon`).
- **Interfaccia Web & Captive Portal**: Una dashboard web moderna e responsiva protetta da login, con la configurazione del Wi-Fi tramite captive portal sull'ESP32-S3.
- **Pagina Network e nome host**: Lo stato di ogni collegamento della scheda (Wi-Fi o Ethernet) e il nome host che la scheda comunica al router.
- **Log remoto e ora di rete**: Invio del System Log a un server syslog (UDP, RFC 3164 o RFC 5424) o a un broker MQTT (righe in JSON), con l'ora da un server NTP e il fuso orario che preferisci.
- **Diagnostica USB**: Un clic nella scheda **System Logs** esporta un file con tutto ciò che l'UPS riporta, da allegare a una segnalazione di bug o di compatibilità.
- **Aggiornamenti Over-The-Air (OTA)**: Carica nuove versioni del firmware direttamente dal browser web senza collegare fisicamente la scheda al PC.
- **LED di stato (ESP32-S3)**: Feedback visivo sulla rete e sull'UPS (in rete, in carica, a batteria, batteria scarica, allarme), con colori, sequenze, soglie della batteria e modalità notte personalizzabili e luminosità regolabile.
- **ESP32-P4 con Ethernet**: Rete via cavo, e PoE sulle schede che lo prevedono, con schede ESP32-P4 come la Waveshare ESP32-P4-ETH (vedi [ESP32-P4 (Ethernet)](#esp32-p4-ethernet)).
- **Ethernet W5500 sull'ESP32-S3**: Rete via cavo, e PoE sulle schede che lo prevedono, con un modulo SPI W5500 o una scheda che lo integra. In modalità Automatic la scheda passa da sola tra cavo e Wi-Fi (vedi [Ethernet con un modulo W5500](#ethernet-con-un-modulo-w5500-esp32-s3)).

## 🔌 UPS Supportati

Il firmware utilizza le mappature HID ufficiali del progetto Network UPS Tools (NUT) e supporta automaticamente diversi produttori:

<details>
<summary><b>Eaton</b> (Clicca per espandere i modelli testati)</summary>

- Serie Eaton 3S
- Eaton 5P 1U
- Eaton Ellipse PRO 650, PRO 1600, Ellipse ECO 650
- MGE Protection Center
</details>

<details>
<summary><b>APC</b> (Clicca per espandere i modelli testati)</summary>

- APC Back-UPS CS 500
- APC BackUPS Pro 900
- APC Back-UPS Pro BN1050M, BGM2200, BR1500GI
- APC Back-UPS XS 700U, XS 1500M
- APC Back-UPS BX750MI, BX950MI, BX1200MI
- APC Back-UPS BXR1200MI
- APC Back-UPS ES 600M1, ES 700G
- APC Smart-UPS 750, 750L, 1000L

**Serie Back-UPS BX:** il firmware APC di questi modelli smette di rispondere alle richieste USB a intervalli irregolari, spesso più volte all'ora (succede anche con NUT su Linux). La scheda si riprende da sola pochi secondi dopo ogni blocco, e lo stato dell'UPS continua ad aggiornarsi fino a quel momento. I client NUT possono comunque vedere i dati non aggiornati per qualche secondo. A volte l'UPS smette anche di inviare il suo stato e continua a rispondere con valori congelati finché non viene scollegato: dopo 15 secondi la scheda segna i dati come non aggiornati e si riavvia, e questo sblocca l'UPS. La serie BXR più recente non ne soffre. ([#60](https://github.com/maverick1982/esp32-nut/issues/60), [#138](https://github.com/maverick1982/esp32-nut/issues/138))

**Smart-UPS:** a volte una richiesta USB resta bloccata. Dalla v1.14.0 la scheda spegne e riaccende la sua porta USB invece di riavviarsi: l'UPS torna in pochi secondi mentre rete, Web UI e server NUT restano attivi. ([#78](https://github.com/maverick1982/esp32-nut/issues/78), [#120](https://github.com/maverick1982/esp32-nut/issues/120))
</details>

<details>
<summary><b>CyberPower</b> (Clicca per espandere i modelli testati)</summary>

- CyberPower UT650EG, UT850EG
- CyberPower CP 1350C / CP1350AVRLCD
- CyberPower CP1500AVRLCDa
- CyberPower CP900EPFCLCD, CP1500EPFCLCD, CP1600EPFCLCD
- CyberPower CP2000EIPFCRM2U
- CyberPower CP1500PFCLCDa
- CyberPower CP1500PFCRM2U
- CyberPower SL700U, SL750U
</details>

<details>
<summary><b>Powercom</b> (Clicca per espandere i modelli testati)</summary>

- Powercom SPD-750U
</details>

<details>
<summary><b>Legrand</b> (Clicca per espandere i modelli testati)</summary>

- Legrand Keor PDU 800
</details>

<details>
<summary><b>Powerwalker</b> (Clicca per espandere i modelli testati)</summary>

- Powerwalker VI 2200 SHL
</details>

<details>
<summary><b>Vertiv / Liebert / Belkin</b> (Clicca per espandere i modelli testati)</summary>

- Vertiv Edge 750 VA (`10af:0002`)
- Liebert GXT3, GXT4, PowerSure PSA, PST / PSI5, PSI 1440 (`10af:0008`, `0000`, `0001`, `0002`, `0004`) (non testati)
- UPS Belkin elencati dal `belkin-hid` di NUT (`050d`) (non testati)

Questi modelli usano le mappature `belkin-hid` di NUT, che correggono gli esponenti sbagliati di tensioni e frequenze dei descrittori Liebert. Il Vertiv Edge 750 VA è testato su un ESP32-S3: risponde a un report con più byte di quanti ne dichiari il suo descrittore, cosa che mandava in crash l'host USB di ESP-IDF, quindi il firmware gli chiede almeno 8 byte per ogni GET_REPORT, come fa NUT. Il Vertiv GXT5 (`10af:1000`) e gli altri prodotti Belkin e Liebert restano al driver generico, come in NUT.

`battery.capacity` è la potenza nominale dell'UPS in VA (`UPS.Flow.ConfigApparentPower`), non la capacità della batteria in Ah, come nel `belkin-hid` di NUT. Questi UPS non riportano `ups.power.nominal`, quindi la scheda non può stimare da sola `ups.realpower`: aggiungere `ups.realpower.nominal` (W, la potenza di targa) come variabile personalizzata nella scheda **NUT Server**, oppure `ups.power.nominal` (VA, per esempio 750) per carico × VA × 0,6.
</details>

<details>
<summary><b>EcoFlow</b> (Clicca per espandere i modelli non testati / forniti dalla community)</summary>

- EcoFlow River 3 Plus
- EcoFlow Delta 3 Plus

**Non testati / forniti dalla community.** Questi modelli sono riconosciuti dal driver ma non sono ancora stati validati su hardware reale.
</details>

<details>
<summary><b>WalleCube</b> (Clicca per espandere i modelli testati)</summary>

- WalleCube Smart UPS W150
</details>

<br>

- **Generici / Altre Marche**: Se la marca dell'UPS non è riconosciuta, il sistema usa un driver generico che legge i valori standard USB HID (carica e autonomia della batteria, carico, tensioni, stato). I valori specifici della marca possono mancare. In questo caso, o per segnalare un problema su un driver esistente, usa il pulsante **Export USB Diagnostics** nella Web UI (tab System Logs) per scaricare un file diagnostico (`usb_diagnostics.json`) e allegalo quando apri una Issue su GitHub.

> [!TIP]
> **Il tuo UPS funziona ma non è nell'elenco?** Segnalacelo con il modulo [UPS Compatibility Report](https://github.com/maverick1982/esp32-nut/issues/new?template=ups_report.yml): lo aggiungeremo ai modelli testati. Allegare il file `usb_diagnostics.json` ci aiuta a verificare le release future sul tuo modello.

### UPS Q\* (Megatec/Q1, `nutdrv_qx`)

Alcuni UPS si presentano sulla USB come dispositivi HID ma inviano i dati con un protocollo della famiglia Megatec/Q1: NUT li gestisce con `nutdrv_qx` invece di `usbhid-ups`. La scheda li riconosce dall'ID USB, come NUT, e usa gli stessi protocolli.

<details>
<summary><b>UPS Q*</b> (Clicca per espandere i modelli testati)</summary>

- VIDA Armour 1200VA (Protocol `hunnox`, novendor attivo)
- IPPON (Protocol `innovatae`)
- IPPON Back Basic 1500 Euro (Protocol `megatec`, bridge USB seriale CH340, solo monitoraggio)
- Salicru SPS SOHO+ 400 (Protocol `innovatae`)
- Legrand KEOR SP 600 VA (Protocol `mustek`)
- Cleanline Evolution 1000 (Protocol `mustek`)
- Powerwalker VI 600 SW (Protocol `mustek`)
- APC SRV2KI-E (Protocol `voltronic`, bridge USB seriale XR21V1410)
</details>

- **Supportati**: gli UPS che NUT gestisce con il sottodriver USB `krauler`, `fabula`, `hunnox` o `cypress`: quelli con ID USB `0001:0000` (per esempio Krauler, Fideltronik/MEC LUPUS, Hunnox e altri UPS con nome prodotto USB `MEC0003`) e quelli con il bridge USB Cypress (per esempio gli UPS Voltronic Power con ID USB `0665:5161`, venduti come Legrand KEOR SP, IPPON e altre marche, Phoenixtec Innova, Unitek Alpha 1200Sx). Protocolli: `voltronic`, `voltronic-qs-hex`, `megatec`, `megatec/old`, `mustek`, `zinto`, `hunnox`, `innovatae` e `q1`.
- **USB seriale**: gli UPS Q\* la cui porta USB è un dispositivo CDC-ACM o un bridge XR21V1410 (`04e2:1410`, per esempio l'APC SRV2KI-E) usano gli stessi protocolli su una linea seriale, come `nutdrv_qx` di NUT su una porta seriale (2400 baud, 8N1). Il System Log mostra le impostazioni della linea e l'export della diagnostica USB ha una sezione `serial` accanto a quella `qx` ([ADR 0014](docs/adr/0014-usb-serial-transport.md)).
- **CH340 (sperimentale)**. Il bridge WCH (`1a86:7523`) usa il driver seriale Q\* a 2400 baud, 8N1. Sull’IPPON Back Basic 1500 Euro, la modalità Automatic ha rilevato `Megatec 0.10`. **I comandi non funzionano in modo affidabile su questo modello. Non fare affidamento sullo spegnimento automatico dell’UPS.** Un test della batteria è partito anche se l’interfaccia web indicava che l’UPS aveva rifiutato il comando. L’ID USB identifica solo il bridge. Collegare solo un UPS a questa porta perché il rilevamento invia comandi seriali.
- **`voltronic`**: le opzioni `ups.conf` del sottodriver voltronic di NUT (impostazioni delle capacità come `bypass_alarm`, `reset_to_default`, i limiti del bypass) non sono ancora offerte: la scheda si comporta come NUT senza di esse.
- **Impostazioni**: se il tuo UPS in NUT richiede `protocol` o `novendor` in `ups.conf`, impostali in **Board Settings** > **Q\* UPS driver** (vedi [Altre Impostazioni](#5-altre-impostazioni)). `langid_fix` viene applicato da solo quando l'UPS ne ha bisogno.
- **Non ancora supportati**: gli UPS Q\* con altri adattatori USB (`phoenix`, `ippon`, `sgs`, … in NUT, per esempio Mustek Powermust `06da:0003` e GE serie EP). La scheda li riconosce e la Web UI indica che non sono ancora supportati.

> [!NOTE]
> Gli UPS con un altro convertitore USB-seriale (CP210x, FTDI, …) o un protocollo proprietario non sono ancora supportati. Un dispositivo USB seriale che la scheda riconosce ma su cui non riesce ad avviare un protocollo viene indicato come non ancora supportato, con il motivo nel System Log ([ADR 0014](docs/adr/0014-usb-serial-transport.md)).

## 📸 Screenshot

| Telemetria UPS | Comandi UPS |
| :---: | :---: |
| [![Telemetria UPS](docs/images/ui-ups.png)](docs/images/ui-ups.png) | [![Comandi UPS](docs/images/ui-commands.png)](docs/images/ui-commands.png) |

| Parametri UPS | Rete |
| :---: | :---: |
| [![Parametri UPS](docs/images/ui-settings.png)](docs/images/ui-settings.png) | [![Rete](docs/images/ui-network.png)](docs/images/ui-network.png) |

| Server NUT | Login Web |
| :---: | :---: |
| [![Server NUT](docs/images/ui-nut.png)](docs/images/ui-nut.png) | [![Login Web](docs/images/ui-weblogin.png)](docs/images/ui-weblogin.png) |

| Log di Sistema | Aggiornamento OTA |
| :---: | :---: |
| [![Log di Sistema](docs/images/ui-logs.png)](docs/images/ui-logs.png) | [![Aggiornamento OTA](docs/images/ui-ota.png)](docs/images/ui-ota.png) |

## 🛠 Requisiti Hardware & Cablaggio

- **Scheda ESP32-S3 o ESP32-P4**: È **obbligatorio** utilizzare una scheda di sviluppo ESP32-S3, oppure una scheda ESP32-P4 con Ethernet tra quelle supportate (vedi [ESP32-P4 (Ethernet)](#esp32-p4-ethernet)), perché questi chip supportano l'USB OTG Host in modo nativo. I normali ESP32 o ESP32-C3 non funzioneranno.
- **Modulo Ethernet W5500 (facoltativo, ESP32-S3)**: per la rete via cavo al posto del Wi-Fi, un modulo W5500 esterno o una scheda che lo integra (vedi [Ethernet con un modulo W5500](#ethernet-con-un-modulo-w5500-esp32-s3)).
- **Cavo USB OTG**: Un adattatore per collegare il cavo USB dell'UPS all'ESP32-S3. La Waveshare ESP32-P4-ETH richiede un cavo diverso (vedi [ESP32-P4 (Ethernet)](#esp32-p4-ethernet)).
- **Hub USB e prolunghe attive**: un cavo USB lungo con amplificatore integrato contiene un hub USB. Sulla porta High-Speed dell'ESP32-P4 un hub High-Speed nasconde l'UPS (un dispositivo Full-Speed): lo stack USB host di ESP-IDF non raggiunge un dispositivo Full-Speed dietro un hub High-Speed. Usa un cavo passivo, oppure metti un isolatore USB solo Full-Speed (basato su ADuM3160) tra la scheda e il cavo. Sull'ESP32-S3, la cui porta USB è solo Full-Speed, un cavo del genere dovrebbe funzionare senza isolatore (non provato). ([#113](https://github.com/maverick1982/esp32-nut/issues/113))

### Configurazione su Board generiche con doppia USB-C (es. Generic ESP32-S3 DevKit)
Molte schede generiche ESP32-S3 con due porte USB-C nascondono delle piazzole (solder pads) sul retro per abilitare la modalità Host. Per ottenere un'installazione pulita senza saldare manualmente fili ai pin GPIO:
1. **Saldare le piazzole "USB-OTG"**: Sul retro della scheda, trova le due piazzole denominate `USB-OTG` e uniscile con una goccia di stagno. Questo convoglia i 5V alla porta `USB`, permettendole di agire da Host per alimentare l'interfaccia USB dell'UPS.
2. **Saldare le piazzole "RGB" (Facoltativo)**: Unisci le piazzole `RGB` se desideri abilitare il LED di stato integrato.
3. **Alimentazione**: Collega un alimentatore da muro alla porta etichettata `COM` (o `UART`).
4. **Dati**: Collega un adattatore USB-C OTG alla porta etichettata `USB` e collegalo all'UPS.

### Arduino Nano ESP32

L'ambiente PlatformIO `arduino-nano-esp32` è dedicato all'Arduino Nano ESP32 (ESP32-S3, flash da 16 MB). La sua USB-C è l'unico controller USB OTG: il firmware usa quindi la variante Arduino ESP32-S3 generica, senza CDC, DFU o il recupero Arduino con doppio tocco. Il controller resta esclusivamente all'USB Host di ESP-IDF e il doppio reset di ESP32-NUT continua ad aprire l'access point di recupero Wi-Fi.

Compila con `pio run -e arduino-nano-esp32`. Durante l'esecuzione non sono disponibili né la seriale USB-C né Arduino DFU; usa la Web UI/System Logs, l'OTA via Wi-Fi oppure la UART hardware per la diagnostica. Per la prima installazione o il recupero, collega **B1 a GND** durante il reset ed esegui il flash dell'immagine completa con il Web Installer o `esptool` a `0x0`.

L'UPS richiede VBUS dall'host oltre a D+, D- e GND. **Provato su hardware:** un adattatore USB-C OTG con porta host USB-A e ingresso di alimentazione USB-C, alimentato da un adattatore Apple USB-A da 5 W, ha enumerato e letto i dati dagli UPS CyberPower CP1500PFCLCDa e CP685AVRG. Usa un'alimentazione adatta sia al Nano sia all'UPS; questo risultato non garantisce la corrente disponibile con ogni combinazione di adattatore e UPS.

### ESP32-P4 (Ethernet)

Al posto dell'ESP32-S3 si può usare una scheda ESP32-P4 con porta Ethernet:
- **Schede supportate**: Waveshare ESP32-P4-ETH (anche la versione PoE), Waveshare ESP32-P4-WIFI6-POE-ETH (provata, [#108](https://github.com/maverick1982/esp32-nut/issues/108); il chip Wi-Fi ESP32-C6 non viene usato, la scheda funziona via Ethernet), Waveshare ESP32-P4-NANO (provata da [Z3r0Auth](https://github.com/Z3r0Auth) su una scheda v3, [#119](https://github.com/maverick1982/esp32-nut/issues/119); stesso cablaggio Ethernet, anche qui l'ESP32-C6 non viene usato) e le schede che seguono il design di riferimento Espressif (PHY IP101). Una scheda cablata in modo diverso richiede un suo profilo: apri una issue.
- **UPS**: sulla porta USB 2.0 High-Speed (l'header a 4 pin J3 sulla Waveshare ESP32-P4-ETH). Su questa scheda la porta USB-C non è una porta host: un adattatore OTG collegato lì non vede mai l'UPS. Usa sul J3 un cavo da JST 1,25 mm a 4 pin a presa USB-A, con tutti e quattro i fili: l'UPS ha bisogno della linea a 5V per rilevare l'host, e con solo GND, D- e D+ collegati non compare. Sulla Waveshare ESP32-P4-NANO la porta High-Speed è la presa USB-A: il cavo dell'UPS si collega direttamente, senza adattatori. ([#140](https://github.com/maverick1982/esp32-nut/discussions/140))
- **Rete**: solo via cavo. L'indirizzo arriva via DHCP e il nome host è `esp32-nut-xxxxxx` (ultimi 3 byte del MAC). Non ci sono Wi-Fi né access point.
- **Due immagini, una per revisione del chip**:

| Immagine | Revisione del chip | Test su hardware |
| :--- | :--- | :--- |
| ESP32-P4 v3.1 or later | v3.1 e successive (produzione attuale) | Provata da [rtadams89](https://github.com/rtadams89) su una scheda v3.2, con un UPS ([#94](https://github.com/maverick1982/esp32-nut/issues/94)) |
| ESP32-P4 before v3 | v1.x (prime schede) | Provata da [rtadams89](https://github.com/rtadams89) su una scheda v1.3, con un UPS |

Per conoscere la revisione, esegui `esptool chip-id` (`esptool.py chip_id` con esptool v4; l'output riporta `Chip is ESP32-P4 (revision v1.3)`) oppure cerca `chip revision: v1.3` nel log di avvio sulla seriale. Le revisioni v2.x e v3.0 non sono supportate da nessuna delle due immagini. Un'immagine per la revisione sbagliata viene rifiutata, dal bootloader in un'installazione completa e dalla scheda in un aggiornamento OTA, quindi basta installare l'altra.

Grazie a [rtadams89](https://github.com/rtadams89) per il supporto ESP32-P4 ed Ethernet.

### Ethernet con un modulo W5500 (ESP32-S3)

Un ESP32-S3 può usare l'Ethernet via cavo con un modulo SPI W5500: un modulo esterno collegato alla DevKit, oppure una scheda con il W5500 integrato. Non esiste uno schema di pin comune tra queste schede, quindi i pin li inserisci sempre tu nella scheda **Network** ([#64](https://github.com/maverick1982/esp32-nut/issues/64)).

- **Fili**: SCK, MOSI, MISO e CS sono obbligatori; INT e RST sono facoltativi. Alimenta il modulo a 3,3 V e collega GND. Senza INT la scheda legge il chip a intervalli regolari; senza RST non viene fatto il reset hardware del modulo.
- **Pin non ammessi** (la pagina li rifiuta): GPIO 19-20 (porta USB dell'UPS), 22-25 (non presenti sull'ESP32-S3), 26-37 (flash e PSRAM), 43-44 (console seriale) e lo stesso GPIO in due campi.
- **Pin di strapping** (GPIO 0, 3, 45, 46): ammessi con un avviso, perché la scheda potrebbe non avviarsi se il modulo ne tiene uno alto o basso all'accensione.
- **Pin del LED di stato** (48 e 38 sulla DevKit, oppure il pin impostato in **Board Settings**): ammessi con un avviso, per le schede che hanno il W5500 su uno di essi, come la LilyGO T-ETH-Elite. Finché il W5500 è attivo e usa uno di questi pin, la scheda non avvia il LED di stato e **Board Settings** ne mostra solo il pin, **LED pin**: se la tua scheda ha il LED altrove, scegli lì un GPIO libero. Con il W5500 spento il LED torna a funzionare, con le impostazioni salvate.
- **Attivazione**: nella scheda **Network**, sezione **Ethernet module (W5500)**, attiva **Use a W5500 module**, inserisci i GPIO e salva. La scheda si riavvia. I valori di esempio in grigio (SCK 12, MOSI 11, MISO 13, CS 10, INT 9, RST 14) sono sei pin adiacenti sul connettore della DevKitC-1, nessuno di strapping.
- **Collegamento da usare** (**Link to use**): con il modulo attivo la sezione W5500 offre tre scelte. È attivo un solo collegamento alla volta e la scheda ha lo stesso nome host su entrambi (quello della scheda **Network**, oppure il predefinito `esp32-nut-xxxxxx`).
  - **Automatic** (predefinito): Ethernet se il cavo ha il link e riceve un indirizzo in DHCP, altrimenti Wi-Fi. Se il cavo viene staccato mentre la scheda è accesa, passa al Wi-Fi entro 30 s e torna all'Ethernet quando il cavo viene ricollegato; ogni passaggio lascia una riga nel **System Log**. Se il cavo ha il link ma il router non gli dà un indirizzo, la scheda resta sul Wi-Fi e riprova il cavo quando viene ricollegato, oppure dopo 5 minuti. Il passaggio richiede una rete Wi-Fi configurata: non va mai verso l'access point né parte da lì.
  - **Ethernet**: solo il cavo. Senza cavo la scheda resta senza rete e lo scrive nel **System Log**; usa il Wi-Fi solo se il W5500 non risponde, così dei pin sbagliati non ti chiudono fuori. Per l'access point usa il doppio reset.
  - **Wi-Fi**: solo il Wi-Fi, il W5500 non viene usato.
- **Stesso indirizzo sui due collegamenti**: su una scheda con Wi-Fi il W5500 usa l'indirizzo MAC del Wi-Fi, quindi il router vede un solo dispositivo e gli dà lo stesso indirizzo via cavo e via Wi-Fi. Una prenotazione DHCP per quel MAC vale per entrambi. La scheda non ha mai un indirizzo su tutti e due insieme: tornando all'Ethernet spegne prima il Wi-Fi e poi chiede l'indirizzo via cavo, quindi resta senza rete per qualche secondo.
- **Dopo un passaggio** il server NUT chiude le sessioni aperte, così i client NUT (Home Assistant, upsmon) si ricollegano subito. Le impostazioni di NUT, syslog, MQTT e NTP valgono su entrambi i collegamenti.
- **Ritorno al Wi-Fi all'avvio**: in Automatic, se il W5500 non risponde (pin errati, modulo assente), se il cavo non ha il link entro 5 s o se il router non dà un indirizzo entro 15 s, la scheda parte in Wi-Fi, oppure in access point se il Wi-Fi non è configurato. In modalità Ethernet solo un W5500 che non risponde manda la scheda al Wi-Fi. Il **System Log** e la sezione W5500 spiegano il motivo. Il doppio reset avvia sempre l'access point.
- **Primo avvio di una scheda con W5500 integrato**: la scheda parte in access point come sempre. Inserisci i pin e attiva il modulo dall'access point (o dopo aver configurato il Wi-Fi): dopo il riavvio la scheda entra in rete via cavo.

**Pin noti.** Verificali sullo schema della tua scheda; per aggiungere una scheda manda una PR.

| Scheda | SCK | MOSI | MISO | CS | INT | RST | Porta USB dell'UPS | Fonte |
| :--- | :-: | :-: | :-: | :-: | :-: | :-: | :--- | :--- |
| Modulo esterno su ESP32-S3 DevKit (Mickel4711) | 12 | 11 | 13 | 10 | 9 | 3 | Porta `USB` della DevKit | [#94](https://github.com/maverick1982/esp32-nut/issues/94), provato ([#64](https://github.com/maverick1982/esp32-nut/issues/64)) |
| Waveshare ESP32-S3-ETH / ESP32-S3-POE-ETH | 13 | 11 | 12 | 14 | 10 | 9 | USB-C, non documentata come host: può servire un adattatore OTG | [Wiki Waveshare](https://www.waveshare.com/wiki/ESP32-S3-ETH), provata con il modulo PoE ([#64](https://github.com/maverick1982/esp32-nut/issues/64)) |
| LilyGO T-ETH-Lite S3 | 10 | 12 | 11 | 9 | 13 | 14 | Non nota | [`utilities.h`](https://github.com/Xinyuan-LilyGO/LilyGO-T-ETH-Series) (il wiki riporta valori diversi) |
| LilyGO T-ETH-Elite (ESP32-S3) | 48 | 21 | 47 | 45 | 14 | - | USB-C; con l'alimentazione PoE porta l'interruttore **OTG SW** su ON perché la porta fornisca i 5 V | [`utilities.h`](https://github.com/Xinyuan-LilyGO/LilyGO-T-ETH-Series) (`LILYGO_T_ETH_ELITE_ESP32S3`); il LED di stato resta spento (GPIO 48), come il LED verde della scheda (GPIO 38); segnalata nella [#200](https://github.com/maverick1982/esp32-nut/issues/200) |

<a id="known-led-pins"></a>

### Pin noti del LED

L'immagine ESP32-S3 pilota un LED indirizzabile (WS2812), per impostazione predefinita sul GPIO 48 come sulla DevKitC-1. Se il LED della tua scheda è su un altro GPIO, impostalo in **Board Settings** > **Status LED** > **LED pin**: il cambio è immediato, senza riavvio. Con un pin sbagliato il LED resta solo spento; i GPIO della porta USB, della flash e della console seriale vengono rifiutati.

Verifica il pin sullo schema della tua scheda; per aggiungere una scheda manda una PR.

| Scheda | Pin del LED | Fonte |
| :--- | :-: | :--- |
| ESP32-S3-DevKitC-1 e schede compatibili | 48 (predefinito) | Provato; il GPIO 38 viene portato alto, per alimentare il LED sulle schede che lo richiedono |
| M5Stack AtomS3 Lite | 35 | [`pins_arduino.h`](https://github.com/espressif/arduino-esp32/blob/master/variants/m5stack_atoms3/pins_arduino.h) di arduino-esp32; LED provato sulla scheda nella [#225](https://github.com/maverick1982/esp32-nut/discussions/225) |

**M5Stack AtomS3 Lite**: alcuni UPS, come l'Eaton Ellipse PRO 1600, non forniscono i 5 V sulla porta USB. In questo caso serve un cavo OTG sdoppiato con un caricatore collegato ([#225](https://github.com/maverick1982/esp32-nut/discussions/225)).

### Case in Stampa 3D (Opzionale)

Trasforma la tua scheda ESP32-S3 nuda in un prodotto finito! Abbiamo disegnato un case elegante da stampare in 3D.

<img src="hardware/case/images/case-front-green-light.jpg" width="400" alt="Case in Stampa 3D">

Scarica i file pronti per la stampa dalla tua piattaforma preferita:
- [**Printables**](https://www.printables.com/model/1794471-case-esp32-nut-server-bridge)
- [**Thingiverse**](https://www.thingiverse.com/thing:7389257)

I file sorgente `.3mf`, il progetto CAD originale `.f3d` e altre foto sono disponibili nella cartella [`hardware/case`](hardware/case).

## 🚀 Guida all'uso

### 1. Caricare il Firmware (Flashing)

**Opzione A: Installazione Zero-Click via Browser (Consigliato)**
Puoi installare il firmware direttamente dal tuo browser senza scaricare alcun programma!
👉 <a href="https://maverick1982.github.io/esp32-nut/" target="_blank">**Installa via Browser**</a>

L'installer ha un pulsante per le schede ESP32-S3 generiche, uno per Arduino Nano ESP32 e due per le schede ESP32-P4, uno per revisione del chip (vedi [ESP32-P4 (Ethernet)](#esp32-p4-ethernet)). Per il Nano, collega **B1 a GND** durante il reset prima di selezionare la porta seriale.

Quando l'installer chiede **"Do you want to erase the device before installing?"**, lascia **"Erase device" deselezionato** e premi **Next** per conservare le impostazioni Wi-Fi e NUT. Selezionalo solo per un'installazione pulita: la scheda riparte come al primo avvio (vedi [Primo Avvio e Configurazione](#2-primo-avvio-e-configurazione)).

Se l'installer trova la scheda ma si ferma con "Failed to initialize", la scheda non è entrata da sola in modalità download. Tieni premuto il pulsante **BOOT** mentre clicchi **Install** (o mentre colleghi il cavo USB) e rilascialo quando l'installer si collega. Se non basta, scrivi il pacchetto della release con esptool (vedi **Pacchetti delle release** qui sotto).

**Opzione B: Compilazione Manuale tramite PlatformIO**
1. Clona questo repository.
2. Apri la cartella del progetto in VSCode con l'estensione PlatformIO installata.
3. Collega il tuo ESP32-S3 al PC (utilizzando la porta USB UART/Prog).
4. Clicca su **Build** e poi su **Upload**.

Gli ambienti PlatformIO sono `esp32-s3-standard`, `arduino-nano-esp32`, `esp32-p4-eth` (ESP32-P4 v3.1 o successive) ed `esp32-p4-eth-v1` (ESP32-P4 prima della v3). Per il Nano entra in modalità ROM download (B1 a GND durante il reset) e carica l'immagine completa; il normale upload Arduino DFU non è supportato da questo firmware.

**Test unitari nativi**
I test unitari girano sul PC con `pio test -e native` e usano il compilatore C++ presente nel `PATH`:
- **Linux**: GCC (per esempio `build-essential` su Debian e Ubuntu).
- **macOS**: Apple Clang (`xcode-select --install`).
- **Windows**: il GCC di [MSYS2](https://www.msys2.org/), ambiente UCRT64. Installa MSYS2, esegui `pacman -S mingw-w64-ucrt-x86_64-gcc` nella shell *MSYS2 UCRT64* e aggiungi `C:\msys64\ucrt64\bin` al `PATH`.

Diversi test confrontano le tabelle dei driver con i sorgenti di NUT, in `nut_repo/` al commit indicato nella prima riga di `nut_repo.commit`. Se `nut_repo/` manca, il primo `pio test -e native` scarica quel commit (serve `git` nel `PATH`); un `nut_repo/` esistente non viene mai modificato. Senza accesso alla rete va clonato a mano: `git clone https://github.com/networkupstools/nut nut_repo`, poi `git -C nut_repo checkout <commit>`.

**Pacchetti delle release**
Ogni [release](https://github.com/maverick1982/esp32-nut/releases) ha uno zip per scheda: `esp32-nut-vX.Y.Z.zip` (ESP32-S3), `esp32-nut-vX.Y.Z-arduino-nano-esp32.zip` (Arduino Nano ESP32), `esp32-nut-vX.Y.Z-esp32-p4-eth.zip` (ESP32-P4 v3.1 o successive) ed `esp32-nut-vX.Y.Z-esp32-p4-eth-v1.zip` (ESP32-P4 prima della v3). Dentro, `firmware.factory.bin` è l'immagine completa da scrivere a `0x0` (per esempio `esptool write-flash 0x0 firmware.factory.bin`, oppure `esptool.py write_flash 0x0 firmware.factory.bin` con esptool v4) e `README.txt` spiega gli altri file. Per un aggiornamento OTA carica lo zip o il suo `firmware.bin`.

### 2. Primo Avvio e Configurazione

> [!NOTE]
> **ESP32-P4 (Ethernet):** non ci sono access point né configurazione del Wi-Fi. Collega il cavo di rete: senza, la scheda non ha alcuna rete e resta in attesa del link (il log seriale ripete `No Ethernet link for N s` ogni minuto). Con il cavo, la scheda prende l'indirizzo via DHCP e parte con le impostazioni NUT predefinite (nessuna credenziale NUT, nome UPS `ups`): i client NUT leggono i dati, e per eseguire comandi da Home Assistant o con `upscmd` vanno impostate le credenziali NUT nella scheda **NUT Server**. Trovala nel router come `esp32-nut-xxxxxx`, apri il suo indirizzo nel browser e prosegui con il login alla Web UI qui sotto. Se perdi le credenziali web, un doppio reset (spegni e riaccendi la scheda entro 3 secondi) apre una finestra di 10 minuti in cui la Web UI permette di crearne di nuove senza la password attuale.

1. Al primo avvio (o in assenza di una configurazione Wi-Fi salvata), l'ESP32 creerà un Access Point chiamato **`ESP32-NUT-xxxxxx`** (Password: `12345678`). `xxxxxx` sono gli stessi 6 caratteri del nome host predefinito della scheda (`esp32-nut-xxxxxx`), in maiuscolo: ogni scheda ha il suo nome, quindi due schede in modalità Access Point nello stesso momento si distinguono. Il System Log mostra il nome all'avvio dell'access point.
   > **Nota:** Per forzare manualmente l'avvio in modalità Access Point (ad esempio per cambiare rete Wi-Fi), collega l'ESP32 all'alimentazione e scollegalo entro 3 secondi. Al successivo avvio, l'ESP32 entrerà in modalità Access Point. (L'AP non si attiva più in automatico alla perdita del segnale). Se la configurazione salvata è valida e nessun dispositivo resta collegato all'access point per 10 minuti, la scheda riparte da sola in modalità normale; finché un dispositivo è collegato resta in modalità Access Point.
2. Connetti il tuo telefono o PC a questa rete Wi-Fi.
3. Si aprirà automaticamente un Captive Portal. In caso contrario, naviga su `http://192.168.4.1`.
4. Apri la scheda **Network**, scrivi nome e password del Wi-Fi in **Connection Setup** e premi **Initialize Connection**. La scheda li salva e si riavvia sulla tua rete.
5. Trova la scheda nel router come `esp32-nut-xxxxxx` e apri il suo indirizzo nel browser.

### 3. 🔐 Login alla Web UI
La Web UI è protetta da nome utente e password.
- **Crea subito le credenziali**: dopo l'aggiornamento a questo firmware (o dopo un flash completo), la prima visita alla Web UI dalla tua rete locale mostra solo il form **Create credentials**. Chi le crea per primo diventa l'amministratore, quindi fallo appena terminato l'aggiornamento.
- **Regole**: nome utente da 1 a 32 caratteri stampabili, password da 8 a 64 byte (da 8 a 64 caratteri ASCII semplici; lettere accentate ed emoji occupano 2-4 byte ciascuna). La password è salvata come hash PBKDF2-SHA256 con salt, mai in chiaro.
- **Tutto richiede il login**: ogni pagina e ogni API, compreso l'aggiornamento firmware OTA.
- **Sessione**: termina dopo 30 minuti senza richieste (un'interfaccia aperta continua ad aggiornarsi, quindi resti connesso finché è aperta) e a ogni riavvio. Per uscire usa il pulsante **Log out** nella barra laterale.
- **Remember me**: se spunti la casella al login, la sessione dura 30 giorni dall'ultima visita e sopravvive a riavvii e aggiornamenti firmware. Al massimo 8 dispositivi possono essere ricordati: il login su un 9° disconnette il più vecchio.
- **Log out of all devices**: il pulsante nella barra laterale chiude tutte le sessioni, comprese quelle ricordate.
- **Password sbagliate**: dopo 5 password sbagliate di fila, ogni tentativo successivo deve attendere 1 s, poi 2, 4… fino a 60 s. Nessun blocco permanente, e intanto NUT continua a funzionare.
- **Comandi di spegnimento**: i comandi di carico e spegnimento (`load.off`, `shutdown.*`, …) si eseguono dalla pagina **UPS Commands** dopo una conferma, anche in modalità Access Point.
- **UPS Settings**: la pagina **UPS Settings** elenca i parametri dell'UPS che puoi cambiare, con i valori attuali. I parametri che commutano prese, bypass o modalità ECO chiedono prima una conferma. I valori salvati sull'ESP32 (`ups.delay.*`, nomi delle prese) hanno il pulsante **Reset to default**.
- **Separate da NUT**: le credenziali della Web UI sono indipendenti da quelle NUT (scheda NUT), che continuano a funzionare come prima per Home Assistant, PeaNUT, `upscmd`, ecc.
- **Modalità Access Point** (doppio reset entro 3 secondi): la Web UI è accessibile senza login, come prima. Dà accesso completo: credenziali, impostazioni NUT, OTA, comandi e parametri dell'UPS. Tieni la finestra Access Point breve.
- ⚠️ **HTTP in chiaro**: la Web UI è servita in HTTP, quindi le password viaggiano non cifrate sulla rete. Usala su una rete locale fidata e non riutilizzare una password usata altrove.
- **Cambiare le credenziali**: apri la scheda **Web Login** (barra laterale, dopo **Board Settings**), inserisci la password attuale e il nuovo nome utente/password. Il salvataggio disconnette tutti gli altri dispositivi; quello in uso resta connesso.
- **Password dimenticata** (il link **Forgot your password?** sotto il form di accesso mostra i passi per la tua scheda, anche per l'ESP32-P4, che non ha l'access point):
  1. Doppio reset entro 3 secondi: la scheda si avvia come access point `ESP32-NUT-xxxxxx` (password `12345678`); i passi di **Forgot your password?** mostrano il nome esatto della tua scheda.
  2. Collegati, apri la Web UI e vai alla scheda **Web Login**.
  3. Imposta le nuove credenziali con **Reset credentials** (senza la password attuale). Tutte le sessioni vengono chiuse.
  4. Riavvia la scheda per tornare sulla rete di casa (ci torna anche da sola 10 minuti dopo che l'ultimo dispositivo si è scollegato dall'access point).
- ⚠️ **In modalità Access Point** la scheda non è sulla rete di casa, quindi i client NUT (Home Assistant, PeaNUT, …) non la raggiungono. Con una configurazione valida il server NUT resta attivo, ma lo raggiungono solo i dispositivi collegati all'access point. Fai il recupero in tempi brevi.
- **Le credenziali restano**: entrare in modalità Access Point non cancella le credenziali della Web UI, e cambiare solo le impostazioni Wi-Fi le mantiene.
### 4. Utilizzo Quotidiano
- Una volta connessa alla rete di casa, la scheda ottiene un indirizzo IP dal tuo router. La scheda **Network** lo mostra; per trovarla sempre allo stesso indirizzo, riservane uno al suo indirizzo MAC nel router.
- **Dashboard Web**: Naviga verso l'indirizzo IP della scheda nel tuo browser per vedere in tempo reale le statistiche dell'UPS (Batteria, Tensione, Carico, ecc.).
- **Temperatura del chip**: la barra laterale mostra la temperatura interna dell'ESP32-S3 o dell'ESP32-P4 (**Chip**), non quella ambientale, letta ogni 30 secondi: verde sotto i 70 °C, ambra da 70 °C, rossa da 85 °C. Resta nascosta finché la scheda non ha una lettura valida.
- **Client NUT**: Configura Home Assistant o il tuo NAS per connettersi all'IP della scheda sulla porta `3493`.
- **Credenziali NUT**: si impostano nella scheda **NUT Server**, insieme al nome dell'UPS. Valgono subito, senza riavvio: i client NUT collegati vengono scollegati e si ricollegano con le impostazioni nuove. Ai client NUT servono per eseguire comandi e cambiare impostazioni (`upscmd`, `upsrw`, comandi di Home Assistant); la lettura dei dati funziona anche senza, come in NUT. Sono facoltative: senza credenziali NUT impostate i client NUT possono solo leggere i dati, e comandi e modifiche delle impostazioni vengono rifiutati (`ERR ACCESS-DENIED`), come fa NUT senza utenti in `upsd.users`. Username e password vanno insieme; lascia vuota la password per conservare quella attuale e usa **Remove NUT credentials** per cancellarle entrambe.
- **Nome dell'UPS**: i client NUT indicano l'UPS con il campo **UPS Name** della scheda NUT (predefinito `ups`), non con il modello, per esempio `upsc ups@192.168.1.50`.
- **Fino a 8 client NUT** possono essere connessi contemporaneamente. Oltre questo numero una nuova connessione viene rifiutata, e il System Log mostra quali indirizzi occupano le connessioni. Un client che sparisce senza chiudere la connessione libera il suo posto dopo circa 90 secondi.
- **Dati non aggiornati**: quando l'UPS non risponde (scollegato, collegamento USB in recupero), i client NUT ricevono `ERR DATA-STALE`, come con NUT.

### 5. Altre Impostazioni
- **Hostname** (scheda **Network**): il nome che la scheda comunica al router, da 1 a 32 lettere, cifre e trattini. Vuoto significa il predefinito `esp32-nut-xxxxxx`. La scheda si riavvia per applicarlo.
- **Modulo Ethernet W5500** (scheda **Network**, ESP32-S3, spento di default): i pin di un W5500 collegato alla scheda e il collegamento da usare (Automatic, Ethernet, Wi-Fi), vedi [Ethernet con un modulo W5500](#ethernet-con-un-modulo-w5500-esp32-s3). La scheda si riavvia per applicarli.
- **Automatic shutdown** (scheda **Board Settings**, disattivato di default): quando l'UPS è a batteria e segnala batteria scarica (`OB LB`), la scheda invia una volta `shutdown.default`, anche senza client NUT collegati, e non lo invia di nuovo finché l'UPS non torna in rete. La soglia è `battery.charge.low` / `battery.runtime.low` dell'UPS (scheda **UPS Settings**). Se l'UPS si riaccende al ritorno della corrente dipende dal modello.
- **Time** (scheda **Board Settings**): NTP attivo di default (`pool.ntp.org`, UTC), con un elenco di fusi orari con ora legale automatica. L'ora serve solo a mostrarla nel System Log e a scriverla nelle righe syslog; senza accesso a Internet la scheda funziona come prima. La barra laterale mostra l'ora della scheda (**Time**, accanto a **Uptime**): verde con l'ora di rete e un fuso diverso da UTC, ambra con **not synced** o finché il fuso resta UTC (quello che lascia un full erase, per cui le ore nei log e nelle righe syslog sono in UTC senza alcun avviso); un clic apre queste impostazioni.
- **Status LED** (scheda **Board Settings**, ESP32-S3): spegnilo, scegline la luminosità o impostane il GPIO ([pin noti del LED](#known-led-pins)). La sezione **LED customization** imposta colori e sequenza di ogni stato, le soglie della batteria, una modalità notte (un'altra luminosità in una fascia oraria giornaliera, che richiede l'ora di rete) e una breve prova rosso-verde-blu all'avvio della scheda. **Test** mostra per 10 secondi i colori e la sequenza scelti, salvati o no, e **Blink white** fa lampeggiare il LED per un minuto per trovare la scheda. I valori predefiniti sono:

  | Stato | Predefinito |
  |---|---|
  | Access point di configurazione | animazione blu e rossa (fissa) |
  | Connessione alla rete | giallo, lampeggio lento |
  | UPS non rilevato | rosso, lampeggio veloce |
  | UPS che non risponde | ciano, lampeggio lento |
  | In rete, batteria carica (o stato sconosciuto) | verde, breve lampo ogni 5 s |
  | In rete, in carica | verde, pulsazione lenta |
  | A batteria, carica buona | arancione alternato al verde |
  | A batteria, carica media (sotto il 50%) | arancione alternato al giallo |
  | A batteria, carica bassa (flag `LB`, o al 20% o meno) | arancione alternato al rosso, più veloce |
  | Allarme (`OVER`, `RB` o `ALARM`) | viola, lampeggio veloce |

  "Carica" vuol dire alla soglia di carica piena o sopra (95% di default, regolabile da 80 a 100; una batteria LiFePO4 di solito resta al 97-98% e non arriva mai a 100%). Decide la percentuale dell'UPS quando l'UPS la fornisce; il flag `CHRG` conta solo quando non la fornisce. Il flag `LB` è quello che vedono i client NUT: con **Ignore the UPS low battery (ignorelb)** attivo nella scheda **NUT Server**, viene dalle soglie impostate lì e non dall'UPS. Una sequenza a due colori (alternate) usa il secondo colore; le altre lo ignorano. Le impostazioni restano in NVS, in un namespace a parte (`led`), e la pagina web usa `GET`/`POST /api/led` e `POST /api/led/preview`.
- **Q\* UPS driver** (scheda **Board Settings**, solo con un [UPS Q\*](#ups-q-megatecq1-nutdrv_qx) collegato): il protocollo rilevato dalla scheda e le opzioni `protocol` e `novendor` di `ups.conf` di NUT. Lascia Protocol su **Automatic** a meno che NUT non richieda un protocollo preciso per il tuo modello: alcuni protocolli rispondono alla stessa interrogazione (`hunnox` viene rilevato come `megatec`), come in NUT. Si applicano subito, senza riavvio.
- **Custom variables** (scheda **NUT Server**): fino a 16 valori che i client NUT vedono al posto di quelli dell'UPS, o come variabili in più. `ups.status`, `ups.status.*`, `device.type` e `driver.parameter.*` non si possono impostare, e una variabile scrivibile con un valore personalizzato diventa di sola lettura. Quando l'UPS non misura la potenza reale, `ups.realpower.nominal` (W, la potenza di targa) permette alla scheda di stimare `ups.realpower` dal carico, mostrata nella card Real Power con il segno "≈ Estimated" e la formula, e ai client NUT; in sua assenza `ups.power.nominal` (VA) dà carico × VA × 0,6. La stima è giusta solo se l'UPS esprime il carico in percentuale dei watt; se lo esprime in percentuale dei VA, la stima viene troppo alta.
- **Remote logging** (scheda **System Logs**, disattivato di default): invia il System Log a un server syslog via UDP, con server, porta (predefinita 514), formato, facility, livello minimo e limite di righe al secondo. Il syslog su UDP non è cifrato: chiunque sulla rete locale può leggere le righe. La sezione **MQTT** dello stesso pannello pubblica ogni riga in JSON (`{id, time, level, msg}`, come l'Export della pagina) su `<topic base>/log` del broker impostato nella scheda **MQTT**, con livello minimo e limite di righe al secondo propri. Il broker non conserva lo storico: per archiviare le righe serve un sottoscrittore sempre collegato (Node-RED, Telegraf).
- **MQTT** (scheda **MQTT**): il broker a cui la scheda pubblica (host, porta predefinita 1883, utente e password facoltativi, topic base predefinito `esp32-nut/<device id>`). La scheda si collega solo mentre un uso di MQTT è attivo (le righe di log, lo stato dell'UPS) e finché non ha inviato le rimozioni delle entità di Home Assistant e pubblica `online` su `<topic base>/availability`; il broker pubblica `offline` quando la scheda sparisce. **Publish UPS state** (disattivato di default, indipendente dalle righe di log) pubblica, con retain, la stringa di stato NUT su `<topic base>/status`, un oggetto JSON con le variabili che vede un client NUT su `<topic base>/state` (i numeri come numeri JSON), a ogni intervallo (10-3600 s, predefinito 30) e subito quando lo stato cambia, e `true`/`false` su `<topic base>/ups_connected`: con l'UPS staccato o i dati scaduti solo `false`, nessun valore vecchio. **Home Assistant discovery** (disattivata di default, richiede Publish UPS state) crea nell'integrazione MQTT di Home Assistant un dispositivo con i sensori dell'UPS (carica, autonomia, tensioni, carico, potenza, temperatura per quanto l'UPS li espone, lo stato e i sensori binari a batteria e batteria scarica), con configurazioni retained sotto il prefisso di discovery (predefinito `homeassistant`); spegnerla, o spegnere lo stato dell'UPS, le rimuove. Se il broker non è raggiungibile, la scheda continua a provare a inviare le rimozioni: la scheda **MQTT** propone allora di rinunciarvi e, dopo la rinuncia, il dispositivo smette di collegarsi entro pochi secondi, senza riavvio; le entità rimaste sul broker restano lì finché non riaccendi e rispegni la discovery con il broker raggiungibile. Si applica subito, senza riavvio. MQTT viaggia su TCP in chiaro, senza TLS: chiunque sulla rete locale può leggere la password del broker e i messaggi, quindi usa un utente dedicato del broker e non esporre il broker su Internet.
- **Recupero automatico**: quando l'UPS smette di rispondere, la scheda recupera da sola il collegamento USB: prima l'interfaccia USB, poi un ciclo di alimentazione della porta USB, poi un riavvio (subito, poi dopo 1, 5 e 15 minuti). Dopo 4 riavvii di fila senza l'UPS smette di riavviarsi (modalità degradata) e il riquadro giallo in cima alla Web UI indica cosa fare.

## 🛠 Supporta il Progetto

Questo progetto è completamente open-source e gratuito.
Se ti è stato utile per integrare il tuo UPS nella domotica o nel tuo server rack, prendi in considerazione l'idea di supportarne lo sviluppo!

⭐ **Il modo più semplice per supportarlo è mettere una stellina al repository su GitHub.** Non costa nulla e aiuta altre persone a trovare il progetto.

Se vuoi fare di più, le donazioni verranno utilizzate per l'acquisto di nuovi modelli di UPS da testare, schede di sviluppo ESP32 e altri strumenti hardware necessari per migliorare il codice e garantire la compatibilità con un numero sempre maggiore di dispositivi.

Puoi supportare il progetto tramite:

[![Ko-fi](https://img.shields.io/badge/Ko--fi-F16061?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/maverick1982)
[![PayPal](https://img.shields.io/badge/PayPal-00457C?style=for-the-badge&logo=paypal&logoColor=white)](https://paypal.me/pasqualecuorpo)

### 💻 Donazioni hardware: un notebook per lo sviluppo

Oggi il limite più grande del progetto è la mia macchina di sviluppo: un notebook di 11 anni su cui ogni ciclo di build e test richiede più di 10 minuti. Un computer più veloce vorrebbe dire correzioni più rapide, più build di test per la community e più modelli di UPS supportati.

Se la tua azienda sta dismettendo dei notebook, uno di questi potrebbe fare una grande differenza. Idealmente:
- **16+ GB di RAM**
- disco **SSD**
- **CPU di non più di 5-6 anni**

Non serve che sia nuovo o perfetto. Se puoi aiutare, scrivi a **support [at] esp32-nut [dot] simplelogin [dot] com**.

Grazie di cuore a chiunque decida di contribuire! 🚀

## 📄 Licenza

Questo progetto è rilasciato sotto licenza **GNU General Public License v3.0 o successiva**. Consulta il file [LICENSE](LICENSE) per maggiori dettagli.

esp32-nut segue il comportamento di [Network UPS Tools](https://networkupstools.org/) (GPL v2 o successiva), e parte delle sue tabelle HID-NUT e della logica dei driver deriva dai sorgenti di NUT. I file derivati riportano gli avvisi di copyright dei file di NUT da cui provengono, e il file [NOTICE](NOTICE) elenca i componenti di terze parti. Le release fino alla v1.8.0 sono state pubblicate con licenza MIT e restano disponibili con quella licenza.
