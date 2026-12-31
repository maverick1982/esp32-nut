---
type: concept
title: "Linee Guida Conformità NUT"
description: "Checklist e best practice per garantire la conformità dei driver ESP32-NUT con i sorgenti ufficiali NUT."
tags: [compliance, nut, driver, linee-guida]
---
# Linee Guida per la Conformità dei Driver ESP32-NUT rispetto a NUT Ufficiale

Questo documento raccoglie la checklist e le best practice per garantire che i driver scritti per **ESP32-NUT** (es. `GenericDriver`, `EatonDriver`, ecc.) mantengano la totale aderenza comportamentale con i sorgenti ufficiali del progetto **Network UPS Tools (NUT)**. 

Deve essere utilizzato come riferimento per la validazione di un nuovo driver o per l'audit di regressioni su driver esistenti.

---

## 1. Mappatura dei Parametri (Naming Convention)
Ogni variabile esposta dall'API JSON e dal server NUT nativo di ESP32 deve rispettare scrupolosamente la nomenclatura ufficiale di NUT (vedi `nut_repo/docs/nut-names.txt`).
*   **EVITARE nomi arbitrari**: Non inventare variabili come `battery.charge.full`. Se la direttiva HID corrisponde alla capacità totale raggiunta a piena carica, il nome ufficiale imposto da NUT (es. nel driver `idowell-hid`) è `battery.capacity.full`.
*   **Mappature per Brand**: Controllare **sempre** il file subdriver specifico in NUT (es. `mge-hid.c` per Eaton, `cps-hid.c` per CyberPower) per accertarsi che il parametro HID che si vuole estrarre sia effettivamente esportato da NUT per quel brand. Se NUT lo ignora intenzionalmente (es. `FullChargeCapacity` in `mge-hid.c`), anche il driver ESP32 corrispondente dovrebbe ignorarlo.

## 2. Unità di Misura (Scaling ed Esponenti)
I dispositivi USB HID possono fornire potenze, capacità e voltaggi con unità di misura ed esponenti variabili. L'implementazione deve affidarsi al parser HID globale in `HIDParser.cpp` per compensare queste unità, replicando la logica di `libhid` di NUT:
*   **Potenze e Voltaggi**: Le unità di Voltaggio (`0x00F0D121` o `0x0000D121`) e Watt/VA richiedono intrinsecamente una scalatura per evitare errori di x10 o x0.1. Il `HIDParser` deve sottrarre `7` all'esponente grezzo per estasiare correttamente i valori in Volt (V) e Watt (W) / VoltAmpere (VA).
*   **Tempi (`runTimeToEmpty`)**: Assicurarsi che i driver applichino la conversione del tempo scalando dinamicamente il valore grezzo (applicando `def->exponent`) per restituire il tempo in **secondi** netti.
*   **Capacità Batteria (`battery.capacity`)**: Lo standard USB HID impone che la *DesignCapacity* venga restituita in **Ampere-secondi (As)** (Unit `0x00101001`). NUT converte sistematicamente questo valore in **Ampere-ora (Ah)** dividendo per `3600.0`. I driver ESP32-NUT devono implementare `val / 3600.0` durante la mappatura.

## 3. Gestione dei Valori Mancanti / Opzionali (JSON e API)
L'assenza di un parametro HID non deve produrre valori fittizi (come `0` spuri).
*   **Comportamento di NUT (upsc)**: Se un UPS non fornisce una specifica informazione, il parametro viene semplicemente **omesso** dall'output.
*   **Comportamento Web UI (JSON)**: Nel file `web_config_server.cpp`, tutte le variabili opzionali o i valori di configurazione (come tensioni nominali, frequenze, capacità, soglie d'allarme) devono essere inseriti nel JSON **solo se il loro valore è maggiore di 0**. 
*   **Eccezioni**: Il parametro `ups.load` (o la potenza reale) può essere legittimamente `0` (0% di carico quando l'UPS è in funzione ma non alimenta nulla), pertanto non va omesso se risulta zero.

## 4. Checklist di Validazione per un Nuovo Driver
Quando si implementa un nuovo driver (es. `RielloDriver.cpp`), eseguire questi controlli incrociati con il rispettivo file NUT (`riello_usb.c` o `usbhid-ups`):

- [ ] I percorsi HID (es. `UPS.PowerSummary.Voltage`) corrispondono a quelli mappati nel driver C di NUT?
- [ ] Le eventuali lambda di conversione (es. `/ 10.0` o `* 2.0`) all'interno del driver ESP32 replicano **esattamente** le funzioni helper presenti nel driver NUT (es. `riello_battery_status`)?
- [ ] Il driver evita di estrarre valori HID che NUT sceglie di scartare per incompatibilità note con quel brand?
- [ ] Le unità di misura (Hz, V, W, %, Ah, sec) esposte nel JSON rispecchiano lo standard globale atteso dalla UI senza doppi moltiplicatori?
- [ ] I campi opzionali non supportati scompaiono dal JSON senza forzare il valore a 0?

## 5. String Descriptors (Manufacturer, Product, Serial)
La lettura delle stringhe identificative dell'UPS (Manufacturer, Product, Serial) deve rispettare il formato standard USB e non deve mai assumere indici "hardcoded" (es. 1, 2, 3).
*   **Comportamento di NUT (usbhid-ups):** NUT legge le stringhe interrogando gli indici `iManufacturer`, `iProduct` e `iSerialNumber` forniti dinamicamente dal Device Descriptor primario al momento della connessione (`dev_desc.iManufacturer`).
*   **Implementazione ESP32:** I driver devono utilizzare `host->_iManufacturer`, `host->_iProduct` e `host->_iSerialNumber` popolati automaticamente da `USBHostUPS` durante l'handshake iniziale. *Qualsiasi tentativo di leggere stringhe con indici arbitrari potrebbe portare a timeout, errori di parsing o valori "garbled" e incrociati (es. seriale al posto del produttore).*

## 6. Polling dei Report e Gestione STALL
Per mantenere l'integrità del bus USB e prevenire errori di `STALL` critici, è tassativo rispettare la direzionalità dei report HID.
*   **Comportamento di NUT (usbhid-ups):** Durante la funzione di aggiornamento (polling), NUT esegue richieste di lettura (`GET_REPORT`) *esclusivamente* verso i report di tipo **Input** (1) e, all'occorrenza, **Feature** (3). NUT non richiede **mai** la lettura dei report di **Output** (2), in quanto per lo standard HID sono riservati alla scrittura (Host verso Device).
*   **Implementazione ESP32:** Il ciclo `loop()` di ogni driver deve filtrare la lista degli endpoint e saltare rigorosamente i report di tipo 2 prima di invocare `host->requestReport()`. Leggere un report di Output causerà un rigetto con `STALL` da parte dell'UPS, che interromperà il flusso USB bloccando l'aggiornamento dei successivi parametri vitali (come Voltaggi o Stati di Rete). Usare sempre il check: `if (u.report_type == 2) continue; // Skip OUTPUT reports`.

## 7. Scostamenti voluti dei protocolli Q*
I protocolli Q* sono copiati riga per riga dai sottodriver di `nutdrv_qx` (ADR 0003, ADR 0013). In questi casi la scheda si comporta in modo diverso da NUT per scelta. Riguardano solo il protocollo `megatec` e nascono dall'IPPON Back Basic 1500 Euro (firmware PE02495.01).
*   **Risposta `#0` a un comando**: NUT considera riuscito un comando solo con `ACK` o senza risposta, quindi con `#0` lo segna come fallito. La scheda lo considera riuscito: su questo UPS il test della batteria parte dopo `#0`, e anche il driver NUT del protocollo testuale CyberPower (`powerp-txt.c`) legge `#0` come esito positivo. Ogni altra risposta, come `#-10`, resta un rifiuto.
*   **`battery.runtime` non numerico**: NUT pubblica il testo delle colonne 22-26 della risposta a `I`, che su questo UPS è una parola del nome del modello (`Basic`). La scheda pubblica la variabile solo se è un numero, altrimenti la omette (sezione 3).

---
*Documento generato e aggiornato sulla base delle analisi di aderenza a NUT del 16 Agosto 2026.*

