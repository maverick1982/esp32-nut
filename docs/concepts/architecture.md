---
type: concept
title: "Architettura Logica del Sistema ESP32-NUT"
description: "Descrive l'architettura software e logica del firmware ESP32-NUT."
tags: [architettura, diagramma, componenti]
---
# Architettura Logica del Sistema ESP32-NUT

Questo documento descrive l'architettura software e logica del firmware **ESP32-NUT**, dettagliando i livelli funzionali, i flussi di dati e l'interazione tra i vari moduli.

---

## 1. Schema Architetturale Generale

```mermaid
graph TB
    %% --- Livello Hardware ---
    subgraph Hardware ["1. Livello Hardware (ESP32-S3)"]
        USB_PORT["Porta USB Host (D+ / D-)"]
        WIFI_PHY["Modulo Radio Wi-Fi (2.4GHz)"]
        LED_PHY["LED Diagnostico GPIO"]
        NVS_STORAGE["Memoria Flash (NVS / Preferences)"]
    end

    %% --- Livello USB Host & Parsing ---
    subgraph USBHostSubsystem ["2. Sottosistema USB Host UPS (lib/USBHostUPS)"]
        USB_ENGINE["USBHostUPS<br/><i>(Driver ESP-IDF, Control EP0 & Interrupt IN)</i>"]
        PARSER["HIDParser<br/><i>(Decodifica Report Descriptor & Usages)</i>"]
        DATA_MODEL["UPSData<br/><i>(Single Source of Truth Telemetria)</i>"]

        subgraph Subdrivers ["Subdriver Specifici (IUPSDriver nucleo neutro, IHidDriver estensione HID via hid())"]
            GENERIC_D["GenericDriver<br/><i>(PDC Standard & Polling loop)</i>"]
            APC_D["APCDriver"]
            CYBER_D["CyberPowerDriver"]
            EATON_D["EatonDriver"]
            PWR_D["PowercomDriver"]
            OPEN_D["OpenUPSDriver"]
        end
    end

    %% --- Livello Core & Orchestrazione ---
    subgraph CoreEngine ["3. Core & Orchestrazione (src/core)"]
        MAIN["Main Orchestrator<br/><i>(setup / loop)</i>"]
        CFG["ConfigManager<br/><i>(Credenziali, Parametri, NVS)</i>"]
        LOGGER["AppLogger<br/><i>(Ring Buffer log su RAM)</i>"]
        DIAG_LED["DiagnosticLED<br/><i>(Macchina a Stati del LED)</i>"]
    end

    %% --- Livello Servizi di Rete ---
    subgraph NetworkSubsystem ["4. Sottosistema Servizi di Rete (src/network & lib/NUTServer)"]
        NET_MGR["AppNetworkManager<br/><i>(Client STA / Access Point & Captive Portal)</i>"]
        NUT_SRV["NUTServer (Porta TCP 3493)<br/><i>(Implementazione Protocollo Ufficiale NUT)</i>"]
        WEB_SRV["WebConfigServer (Porta HTTP 80)<br/><i>(Dashboard, Configurazione & Diagnostica USB)</i>"]
    end

    %% --- Attori Esterni ---
    subgraph External ["5. Periferiche & Client Esterni"]
        UPS_DEV["UPS Fisico (USB HID)"]
        NUT_CLIENTS["Client NUT<br/><i>(Home Assistant, Synology, TrueNAS, upsc)</i>"]
        BROWSER["Browser Web<br/><i>(Dashboard utente & Diagnostica)</i>"]
    end

    %% --- Connessioni Fisiche ---
    UPS_DEV <==>|"Cavo USB"| USB_PORT
    USB_PORT <==> USB_ENGINE
    LED_PHY <--- DIAG_LED
    NVS_STORAGE <===> CFG
    WIFI_PHY <===> NET_MGR

    %% --- Orchestrazione Main ---
    MAIN -->|"Inizializza & Tick"| CFG
    MAIN -->|"Inizializza & Tick"| NET_MGR
    MAIN -->|"Inizializza & Tick"| USB_ENGINE
    MAIN -->|"Inizializza & Tick"| NUT_SRV
    MAIN -->|"Inizializza & Tick"| WEB_SRV
    MAIN -->|"Aggiorna stato"| DIAG_LED

    %% --- Flusso USB ---
    USB_ENGINE -->|"Descriptor Raw"| PARSER
    PARSER -->|"Struttura Usages"| USB_ENGINE
    USB_ENGINE -->|"Assegna driver per VID/PID"| Subdrivers
    Subdrivers -->|"Aggiorna metriche decodificate"| DATA_MODEL

    %% --- Flusso Dati & Servizi ---
    DATA_MODEL -.->|"Lettura telemetria"| NUT_SRV
    DATA_MODEL -.->|"Lettura telemetria"| WEB_SRV
    USB_ENGINE -.->|"Generazione dump diagnostico"| WEB_SRV
    LOGGER -.->|"Stream log"| WEB_SRV

    %% --- Rete verso l'esterno ---
    NUT_SRV <==>|"Protocollo NUT (TCP 3493)"| NUT_CLIENTS
    WEB_SRV <==>|"HTTP (Porta 80)"| BROWSER
```

---

## 2. Diagramma di Sequenza: Flusso di Polling & Rete

Il seguente diagramma illustra come i dati viaggiano dall'UPS fisico fino ai client di monitoraggio esterni (es. Home Assistant o interfaccia Web).

```mermaid
sequenceDiagram
    autonumber
    participant UPS as UPS Fisico (USB)
    participant Engine as USBHostUPS & Driver
    participant Model as UPSData (Stato Condiviso)
    participant NUT as NUTServer (TCP 3493)
    participant Web as WebConfigServer (HTTP 80)
    participant Client as Home Assistant / Browser

    Note over Engine,UPS: Ciclo di Polling (ogni 2s) & Interrupt Asincroni
    alt Evento Spontaneo (Interrupt IN)
        UPS-->>Engine: Pacchetto Interrupt IN (Variazione stato linea/batteria)
        Engine->>Engine: decodeReport(report_id, type=1)
        Engine->>Model: Aggiorna flag stato (acPresent, discharging, ecc.)
    else Polling Periodico (Control Transfer EP0)
        Engine->>UPS: GET_REPORT (Feature / Input Report)
        UPS-->>Engine: Payload Report Dati (Tensione, Carica, Carico)
        Engine->>Engine: decodeReport(report_id, type=3) con fattori di scala
        Engine->>Model: Aggiorna metriche numeriche
    end

    Note over NUT,Client: Richiesta Client di Rete
    alt Richiesta Client NUT
        Client->>NUT: GET VAR ups battery.charge
        NUT->>Model: Legge remainingCapacity
        Model-->>NUT: 100
        NUT-->>Client: VAR ups battery.charge "100"
    else Accesso Web Dashboard
        Client->>Web: GET /api/status (o pagina HTML)
        Web->>Model: Legge snapshot telemetria
        Model-->>Web: JSON { inputVoltage: 230.0, load: 15, ... }
        Web-->>Client: 200 OK (Render Dashboard)
    end
```

---

## 3. Descrizione Funzionale dei Livelli

| Livello | Responsabilità Principali | Componenti Chiave |
| :--- | :--- | :--- |
| **1. Hardware** | Connettività fisica USB Host, modulo radio Wi-Fi, pinout GPIO LED, memoria Flash non volatile. | ESP32-S3 SoC, NVS, GPIO LED |
| **2. USB Host & Driver** | Gestione stack USB host ESP-IDF, enumerazione periferiche, parsing alberi HID, elaborazione quirks, driver specializzati per marca/modello e memorizzazione telemetria. | `USBHostUPS`, `HIDParser`, `IUPSDriver`, `IHidDriver`, `DriverDispatch`, `UPSData` |
| **3. Core & Orchestrazione** | Ciclo di vita applicativo, fallback fail-safe (Access Point / Station), log di sistema su ring buffer RAM e indicazione visiva tramite LED diagnostico. | `main.cpp`, `ConfigManager`, `AppLogger`, `DiagnosticLED` |
| **4. Servizi di Rete** | Gestione interfaccia di rete (Wi-Fi STA o SoftAP con Captive Portal), server conforme al protocollo Network UPS Tools (NUT) su TCP 3493 e Web Server di configurazione/diagnostica su porta 80. | `AppNetworkManager`, `NUTServer`, `WebConfigServer` |
| **5. Client Esterni** | Dispositivi UPS monitorati, piattaforme di domotica e automazione (Home Assistant), NAS (Synology, QNAP, TrueNAS), client CLI `upsc` e browser web dell'utente. | Client NUT, Dashboard Web, UPS |

**Driver: nucleo ed estensioni per famiglia (ADR 0013, US-131).** `IUPSDriver` contiene solo ciò che l'host chiede a ogni driver, di qualunque famiglia di protocollo: nome, `setup()`, `poll()`, primo poll completo, stringhe del dispositivo, `control()`, ritardi e valori lato driver. I metodi della famiglia HID (decodifica dei report, piano dei SET VAR, lunghezze delle richieste, watchdog degli INPUT, beeper, righe dei comandi, percorsi di `ups.delay.*`) stanno in `IHidDriver`, raggiunta solo con `hid()`, che vale `nullptr` per un driver di un'altra famiglia. `USBHostUPS` arriva a quei metodi solo attraverso `DriverDispatch.h`, l'unico punto dell'host che chiama `hid()`: un driver non HID non riceve mai una chiamata HID.

**Scelta della famiglia all'aggancio (ADR 0013 sezione 2, US-132).** `USBHostUPS::claimInterface()` sceglie la famiglia prima di leggere il report descriptor, con `DriverRegistry::match()` su VID, PID e stringhe: prima le righe HID esplicite, poi le righe Q* (copia di `qx_usb_id[]` di `nutdrv_qx`), infine il fallback HID generico, tenuto solo per un'interfaccia con pagine UPS (0x84) o Battery (0x85). Un UPS Q* tiene l'interfaccia 0 senza pipe IN, cache dei report, watchdog degli INPUT né lettura diagnostica; finché il driver Q* non c'è, `isConnected()` resta falso e la Web UI lo mostra come "Not supported yet" tramite `IUpsSource::unsupportedDevice()`.

**Motore Q* (ADR 0013 sezione 4, US-133).** I protocolli Q* sono copie riga per riga dei file `nutdrv_qx_<nome>.c` di NUT: una tabella `static const QxItem[]` (le colonne di `item_t` senza `answer`/`value`) e un `QxSubdriver` per protocollo (`QxVoltronic.cpp`, `QxVoltronicQsHex.cpp`, `QxMegatec.cpp`, `QxQ1.cpp`, `QxMustek.cpp`, `QxMegatecOld.cpp`, `QxZinto.cpp`, `QxHunnox.cpp`, `QxInnovatae.cpp`, elencati in `QxProtocols.h`). Le variabili di modulo che un protocollo cambia a runtime (in voltronic capacità, limiti di bypass, numero di batterie) stanno nell'istanza del motore (`subdriverState<T>()`) e tornano allo stato iniziale con `reset()`; gli intervalli `info_rw` che voltronic scrive a runtime arrivano al motore con `QxSubdriver::info_rw`, così le tabelle restano costanti. Le funzioni comuni dei protocolli derivati da Megatec (claim, bit di stato, comandi di spegnimento e test) sono in `QxBlazerCommon`, portato una volta da `nutdrv_qx_blazer-common.c`. `QxEngine` esegue una tabella su un `IQxTransport` (un comando, una risposta, come i `*_command()` di NUT) con le fasi di `nutdrv_qx.c`: `claim()`, `initUps()`, `initInfo()`, poi `updateInfo()` a ogni poll (righe statiche all'avvio, semi-statiche ogni 30 s, stato a ogni poll; dati stale dopo i fallimenti consecutivi di NUT). Lo stato per riga (flag) e i buffer di lavoro stanno nell'istanza, le tabelle restano costanti. I bit di stato finiscono negli stessi flag `ups.status.*` dei driver HID, quindi `ups.status` ha un solo calcolo. È logica pura, provata in nativo con le tabelle `testing_t` di NUT (`test_qx_engine`, `test_qx_protocols`); l'host la usa tramite `QxDriver` (US-136).

**Riconoscimento del protocollo Q* (ADR 0013 sezione 4, US-134).** `QxProber` porta `subdriver_matcher()` di NUT: prova i protocolli di `QX_SUBDRIVER_LIST` nell'ordine di `subdriver_list[]` (i protocolli non ancora portati sono commenti al loro posto, l'ordine non cambia), ciascuno fino a `QX_MAXTRIES` (3) volte con il suo claim. Diversamente da NUT fa un solo tentativo per chiamata di `step()`, così il task di poll non resta fermo su un intero giro, e un giro senza esito non è fatale: scrive una volta per aggancio `[Q*] Device not supported!` e riparte dopo 30 s, con intervallo raddoppiato fino a 10 minuti. Con un protocollo forzato (`configure()`, il `protocol` di `ups.conf`, nome fino al primo spazio senza maiuscole: `megatec/old`, `q1`, …) prova solo quello. Al riconoscimento scrive `[Q*] Using protocol: <nome versione>` e consegna il motore con `takeEngine()`, già passato dal claim; il chiamante prosegue con `initUps()`/`initInfo()`. Un solo `QxEngine` (circa 4 KB) per aggancio, riportato con `QxEngine::reset()` allo stato iniziale per ogni protocollo provato, così un giro non alloca e libera memoria a ogni protocollo. Tempo e log arrivano dal chiamante, `QxDriver` (US-136), che lo esegue sui dati ombra. Un claim che in NUT dorme (`voltronic_claim()`: 5 s prima di richiedere `QGS` a un UPS muto) chiede invece una pausa al prober (`QxEngine::pauseClaim()`, `Step::Paused`): i passi della pausa non mandano niente, poi lo stesso tentativo prosegue, quindi il task di poll non resta fermo per 5 s. Il prober tiene le statistiche del giro in corso o dell'ultimo (durata, tentativi e pause per protocollo): la durata va dal primo tentativo alla fine di quello che riconosce o chiude il giro, misurata con l'orologio del trasporto che `QxDriver` passa al prober. Finiscono nella riga `[Q*] Protocol found in <s> s, tries: ...` del System Log e in `probe_ms`/`probe_attempts` dell'oggetto `qx` dell'export. Conseguenza dell'ordine di NUT: un UPS che risponde solo a `Q1` viene preso da `innovatae` (claim con il solo `Q1`, prima di `q1`), come in NUT; `q1` si raggiunge solo forzandolo. Lo stesso vale per `hunnox` (US-138): ha lo stesso claim di `zinto`, che viene prima, quindi va forzato, come in NUT.

**Comandi e SET VAR Q* (ADR 0013 sezione 4, US-135).** `QxEngine::instcmd()` e `QxEngine::setvar()` (`QxEngineControl.cpp`) portano `instcmd()` e `setvar()` di `nutdrv_qx.c` con gli stessi esiti: il comando della riga `QX_FLAG_CMD` con il suo preprocess (per esempio `S.5R0003` per `shutdown.return` con i ritardi predefiniti), i ripieghi su `load.*.delay`, la risposta confrontata con `accepted`/`rejected` del protocollo, e per SET VAR i controlli di intervallo, enumerazione e lunghezza da `info_rw`. `ups.delay.*` resta una variabile lato server, come in NUT. `QxControl` è l'`IUpsControl` dei driver Q*: come `HidControl` è statico e senza stato, ma non tocca il motore. Passa dai tre metodi neutri di `IUpsControlPort` (`driverCommands`, `runDriverCommand`, `runDriverSetVariable`, che di default non offrono nulla, quindi l'host HID non cambia) e non usa mai l'accesso HID della porta (verificato da `test_hid_transport`). Gestisce da sé solo `shutdown.default`, che porta `upsdrv_shutdown()`: `shutdown.stop` e poi `shutdown.return`, fino a 3 tentativi ciascuno, un tentativo per riga di log. L'host esegue questi metodi nel task di poll (paragrafo seguente); li provano `test_qx_control` con una porta finta e `test_qx_driver` con il driver intero.

**Driver Q* nell'host (ADR 0013 sezioni 2, 3 e 5, US-136).** Quando `DriverRegistry` indica una riga Q* con un trasporto portato in `QxUsbTransports` (oggi krauler, fabula e hunnox, US-137), `claimQxInterface()` crea il `QxUsbTransport` del sottodriver e un `QxDriver` (`IUPSDriver` con l'estensione `qx()`, driver `nutdrv_qx`), e apre la pipe IN solo se il trasporto la chiede. Tutto il lavoro USB resta nel task di poll e nessun lock applicativo è tenuto durante un trasferimento: le primitive di `USBHostUPS::QxUsbPort` (`IQxUsbPrimitives`: SET_REPORT, descrittore stringa, lettura e svuotamento della pipe IN) sono chiamate solo dal task di poll e rifiutano la chiamata senza dispositivo, con il link in pausa o a budget scaduto, e `QxDriver` lavora su un `UPSData` ombra che pubblica sotto il lock dell'host solo quando qualcosa è cambiato. Ogni comando ha un budget dichiarato dal trasporto (`commandBudgetMs()`, loopback 2 s, krauler/fabula 3 s, hunnox 4,5 s), fatto rispettare dalle primitive con una scadenza; un passo di poll esegue un solo comando (riconoscimento, `initInfoStep()`, `updateInfoStep()`: il walk di `QxEngine` a passi), quindi resta entro `2 × budget + 1,5 s` e mai oltre 12 s, lontano dai 30 s del Task WDT. Durante un comando i frammenti della pipe IN si prendono dalla coda degli eventi; gli altri eventi (stacco, errori) finiscono in un `EventBacklog` di 8 posti e `processEvents()` li tratta per primi, in ordine. Comandi istantanei e SET VAR arrivano da altri task in una casella a un posto servita dal task di poll al posto di un passo (mai con `_op_mutex`, che il task di poll tiene durante `service()`), con attesa limitata e abbandono per generazione (logica pura in `QxRequestBox`, con lock e semafori dietro interfacce, provata in nativo, US-137); durante l'attesa il chiamante alimenta il proprio Task WDT ogni secondo, perché `shutdown.default` manda fino a sei richieste di fila dal loopTask (TWDT di 30 s). Durante il back-off del collegamento il driver salta il passo, come i driver HID. Il primo dato di un UPS Q* si attende senza limite di tempo (`firstDataWaitBounded()` falso: il riconoscimento può durare più giri), `dataStale()` riporta i dati stale del motore, e `[Q*] Communications with the UPS lost` / `re-established` vanno nel log una volta per evento. L'export diagnostico ha l'oggetto `qx` (trasporto, protocollo, esito del riconoscimento, ultimi 20 scambi con risposta in testo ed esadecimale e ora della scheda) solo con un UPS Q*; l'export HID non cambia.

**Trasporti della famiglia krauler (ADR 0013 sezione 3, US-137).** `QxUsbKrauler` porta `krauler_command()`, `fabula_command()`, `hunnox_command()` e la sequenza preliminare di `hunnox_protocol()` di `nutdrv_qx.c`: il comando Megatec diventa l'indice di uno string descriptor e la risposta è quella stringa. Senza `langid_fix` (non portato, come `noscanlangid`; `novendor` arriva con US-138) NUT legge con `usb_get_string_simple()`, cioè `libusb_get_string_descriptor_ascii()`, copiata in `qxGetStringAscii()`: a ogni comando prima la lista dei langid (stringa 0, 255 byte), poi l'indice con il primo langid, conversione in ASCII con `?`. Un comando che il trasporto non sa codificare restituisce l'eco senza trasferimenti, e il motore lo tratta come fallito, come in NUT. hunnox manda prima di ogni comando le letture preliminari con langid 0x0409 (step tenuto dal trasporto, quindi per tutto un aggancio, come lo `static` di NUT), limita la risposta a 101 caratteri e non aggiunge il ``; le tre letture iniziali da 1026 byte di NUT chiedono 255 byte, il massimo di `hid_host`. Quando dopo un ripristino o uno stato Held viene riconosciuto un protocollo diverso dal precedente, `QxDriver` toglie dai dati ombra (e quindi ai client NUT) le chiavi del vecchio protocollo, tenendo `driver.name`, `ups.vendorid` e `ups.productid`.

**UPS su USB seriale (ADR 0014).** Un dispositivo senza interfaccia HID va alla famiglia `USB_SERIAL`: `DriverRegistry::matchSerial()` riconosce le righe esplicite (`04e2:1410` → adattatore `xr21v141x`) e poi un dispositivo CDC-ACM standard (`cdc-acm`). Il driver `usb_host_cdc_acm` di Espressif (in `lib/`, ADR 0014 sezione 1) è un secondo client dello stesso USB host di `hid_host`. `UsbSerialHost` ha una coda di eventi propria: i callback del driver copiano solo i dati (record del dispositivo, eventi, byte ricevuti) e la classificazione, l'apertura per indirizzo e le impostazioni della linea avvengono nel task di poll; il percorso degli eventi HID non cambia. `ISerialPort` è l'unica interfaccia vista dagli strati superiori (linea, DTR/RTS, scrittura e lettura con timeout, svuotamento, contatori); le scritture oltre i 64 byte del buffer OUT vanno a pezzi. I byte ricevuti passano per un buffer circolare senza lock (`SerialRxBuffer`, 1 KB) tra il callback e il task di poll, allocato solo mentre una porta è aperta. Per l'XR21V1410, `XrUartSetup.h` toglie il controllo di flusso RTS/CTS che il chip attiva da solo, dopo ogni richiesta CDC-ACM. `QxSerialTransport` porta il percorso seriale di `qx_command()` (svuotamento, invio, una riga entro `SER_WAIT_SEC`) con la linea di `upsdrv_initups()` (2400 8N1, DTR attivo, RTS spento, 1,1 s di assestamento), quindi motore, protocolli, riconoscimento e comandi Q* sono gli stessi dei bridge HID. Il `QxDriver` di un dispositivo seriale è il driver dell'host come quello di un bridge Q*; `USBHostUPS::service()` lo esegue in `serviceSerialDriver()` prima della supervisione HID, che per lui non gira: come `nutdrv_qx` su una porta seriale, i comandi falliti rendono stale i dati e il riconoscimento riprova con il suo back-off, senza ciclo della porta né riavvio. Con un hub che porta un UPS HID e un dispositivo seriale, la porta è dell'UPS HID in qualunque ordine di enumerazione (`UsbPortOwner.h`, provato in nativo): il fallback di classe prende qualunque dispositivo CDC-ACM, che può non essere un UPS. Un UPS HID che arriva libera l'UPS seriale e, quando se ne va, un dispositivo seriale aperto riprende il driver Q*. L'export diagnostico ha l'oggetto `serial` (dispositivo, adattatore, interfacce, esito dell'apertura, contatori, ultimo evento ed errore) accanto all'oggetto `qx`, con trasporto `serial`.

**Impostazioni `protocol` e `novendor` (ADR 0013, US-138).** Sono le opzioni di `ups.conf` del driver Q* e stanno in Board Settings, perché sono configurazione della scheda e non variabili dell'UPS: `BoardSettings::qx_protocol` (`""` = riconoscimento automatico, altrimenti il nome minuscolo di un protocollo di `QX_SUBDRIVER_LIST`) e `qx_novendor`, nel namespace NVS `board` con le chiavi `qx_proto` e `qx_novendor`; `sanitize()` riporta ad automatico un nome sconosciuto, così un valore sbagliato lascia solo l'UPS senza dati (ADR 0010). `GET /api/board` restituisce l'oggetto `qx` (valori, nomi dei protocolli, protocollo riconosciuto) solo con un `QxDriver` agganciato, e la Web UI mostra la sezione "Q* UPS driver" solo in quel caso. Il salvataggio passa per `USBHostUPS::setQxSettings()`, che sotto `_mutex` copia i valori e incrementa una generazione; il task di poll, prima del passo del driver, applica una generazione nuova con `QxDriver::configure()` senza lock (il driver viene creato e distrutto solo dal task di poll). `configure()` passa protocollo e opzioni a `QxProber` e al trasporto (`QxUsbTransport::setOptions()`: hunnox salta l'indice 0x0c nella sequenza preliminare con `novendor`, come `hunnox_protocol()`); se il driver era già partito torna al riconoscimento, toglie le chiavi del protocollo precedente (tranne le tre di identità) e scrive `[Q*] Settings changed (...)`. L'host torna ad attendere il primo dato come dopo un aggancio (dati stale per i client NUT nel frattempo), senza riavviare la scheda. Un aggancio successivo usa i valori in vigore, caricati dalla NVS all'avvio. `novendor` serve agli UPS dietro il trasporto hunnox, che non codifica `FW?`: senza, il claim di `blazer_claim` fallisce (#91).


**Impostazioni del server NUT senza riavvio (US-124).** `POST /api/nut/config` salva nome UPS e credenziali NUT e, se il salvataggio riesce, li passa a `NUTServer::applyConfig()`. La Web UI e il server NUT girano nello stesso task (il `loop()` principale), quindi non serve un lock. `applyConfig()` normalizza il nome come `begin()` e lo confronta con username e password in uso: con gli stessi valori non cambia niente e le sessioni restano aperte. Con un valore diverso sostituisce la configurazione e chiude tutte le sessioni (`CloseReason::ConfigChanged`), perché il server segna un client come autenticato al comando `PASSWORD` e non lo ricontrolla più: i client si ricollegano e vengono verificati con le impostazioni nuove. Il System Log riceve una sola riga con il numero di sessioni chiuse, senza le credenziali. La risposta (`{"applied","restart":false,"changed","sessions_closed"}`) dice alla pagina cosa è successo. In access point senza configurazione valida il server NUT non è avviato (`isRunning()` falso): la configurazione è salvata e la legge `begin()` all'avvio successivo.

**Credenziali NUT facoltative come in NUT (US-125).** `NUTServer::hasCredentials()` vale quando username e password sono entrambi impostati. Senza credenziali il server si comporta come upsd senza utenti in `upsd.users`: `LIST`, `GET`, `VER` e `NETVER` restano liberi, mentre `INSTCMD` e `SET VAR` passano prima dal controllo `FLAG_USER` di `check_command()`, che vale anche senza utenti (`ERR USERNAME-REQUIRED` / `ERR PASSWORD-REQUIRED` se il client non li ha inviati), e poi vengono rifiutati con `ERR ACCESS-DENIED` (`user_checkinstcmd()` / `user_checkaction()` senza utenti). Ogni rifiuto di `INSTCMD` senza credenziali scrive una riga WARN nel System Log, `SET VAR` usa la riga di rifiuto che aveva già. L'unico scostamento da upsd è `LOGIN`: senza credenziali resta ammesso, anche senza USERNAME, così `upsmon` continua a collegarsi senza errori (upsd lo rifiuterebbe in `net_login()`; decisione dell'utente). Il caso `USERNAME ""` + `PASSWORD ""`, che coinciderebbe con le credenziali vuote, non apre i comandi. `POST /api/nut/config` unisce il body alla configurazione salvata con `WebApiJson::nutConfigFromBody()`: una password vuota o assente conserva quella salvata, `remove_credentials: true` cancella username e password, e username e password devono essere entrambi presenti o entrambi assenti (altrimenti 400). `GET /api/config` dice solo se una password è salvata (`has_password`), mai quale. I comandi dalla web UI e lo spegnimento automatico non passano dal server NUT e non dipendono dalle credenziali NUT.
