---
type: plan
title: "Supporto MQTT (stato UPS e log)"
description: "Analisi preliminare: pubblicazione via MQTT dello stato dell'UPS e dei log, con esp-mqtt del core Arduino."
tags: [piano, analisi, mqtt, home-assistant, log]
---
# Supporto MQTT (stato UPS e log)

**Data:** 2026-10-20 (aggiornato il 2026-12-08: solo MQTT in chiaro, §5; pagine della Web UI e usi indipendenti, §4; fasi, §7)  
**Stato:** Fasi 1-3 nel backlog come US-168, US-169 e US-170 (§7); fase 1 implementata in US-168, fase 2 in US-169, fase 3 in US-170  
**Obiettivo:** Valutare l'aggiunta di un client MQTT che pubblichi lo stato dell'UPS e i log del firmware, per chi usa Home Assistant senza l'integrazione NUT o altre piattaforme (ioBroker, Node-RED, openHAB).

---

## 1. Fattibilità

- Il client MQTT ufficiale di ESP-IDF, **`esp-mqtt`**, è già incluso nel core Arduino precompilato che usiamo (pioarduino 51.03.04): `framework-arduinoespressif32-libs/esp32s3/lib/libmqtt.a` e `include/mqtt/esp-mqtt/include/mqtt_client.h`. Non serve nessuna libreria esterna.
- `esp-mqtt` gira in un task suo, si riconnette da solo e supporta QoS, Last Will e TLS (il TLS non lo useremo, vedi §5). Non blocca il loopTask, quindi non interferisce con il watchdog (issue #47, ADR 0008).
- **Spazio:** la partizione app è di 4 MB (`partitions.csv`, `0x3F0000`) e il firmware occupa circa 2 MB.
- Non tocca il layer USB né il server NUT: è un'aggiunta isolata, a basso rischio.
- Al 2026-10-20 non risultano issue che chiedano MQTT.

---

## 2. Stato dell'UPS

- **Uso indipendente:** si accende con "Publish UPS state" nella scheda MQTT (§4), separato dall'invio dei log. Chi monitora l'UPS con NUT può usare MQTT solo per i log.
- **Fonte:** `UPSData`, che contiene già tutte le variabili (le stesse che vede un client NUT, senza le chiavi interne `ups.status.*`, vedi US-088).
- **Quando:** a intervalli regolari (configurabile, per esempio 30 s) e **subito** quando cambia `ups.status` (OL → OB, comparsa di LB).
- **Topic proposti:**
  - `esp32-nut/<id>/status`: la stringa di stato (`OL`, `OB DISCHRG LB`, …);
  - `esp32-nut/<id>/state`: un JSON con tutte le variabili, oppure un topic per variabile (da decidere: il JSON è più leggero, i topic singoli sono più comodi per Node-RED). Deciso in US-169: un JSON piatto con le variabili di `LIST VAR` e i numeri come numeri JSON, più `esp32-nut/<id>/ups_connected` (`false` con l'UPS scollegato o i dati scaduti, senza valori vecchi);
  - `esp32-nut/<id>/availability`: Last Will con `online`/`offline`, per sapere se la scheda è viva. Fa parte della connessione, non dello stato: c'è anche con i soli log.
- `<id>` può riusare l'ID dispositivo già calcolato dal modello della scheda e dal MAC (vedi #50).
- **Autodiscovery di Home Assistant** (fase successiva): topic `homeassistant/sensor/<id>/…/config` per creare i sensori in automatico. È il valore aggiunto principale per chi non usa l'integrazione NUT. Si disattiva quando "Publish UPS state" è spento. Deciso in US-170: spegnere lo stato rimuove anche le configurazioni (payload vuoto retained su ogni topic), perché le entità leggono i topic dello stato; prefisso predefinito `homeassistant`, un'entità per ciascuna delle variabili principali esposte dall'UPS più lo stato e due sensori binari (a batteria, batteria scarica).

---

## 3. Log

Il core dei log remoti esiste già: [ADR 0012](../adr/0012-remote-log-outputs.md) (US-116, issue #69). `AppLogger` mette ogni riga in una coda senza attese, il task `log_out` la passa a ogni uscita abilitata con il suo livello minimo e il suo limite di righe al secondo; le righe che un'uscita scrive su se stessa (`tag()`) non le tornano indietro.

- MQTT sarà la seconda uscita del fanout, dopo il syslog: un `ILogOutput` nel modulo `mqtt` con `tag()` = `"[MQTT]"`, che consegna dal task `log_out` con `esp_mqtt_client_enqueue()`, senza aspettare il broker.
- In System Logs resteranno solo l'invio dei log a MQTT, il livello e il limite; la connessione al broker andrà nella pagina MQTT (§4).
- Topic proposto: `esp32-nut/<id>/log`, payload JSON coerente con l'export della Web UI (`{id, time, level, msg}`).
- **Archiviazione:** il broker non conserva lo storico (al più l'ultimo messaggio retained di un topic, che per i log non serve). Le righe pubblicate senza un subscriber collegato vanno perse. Per salvarle serve un client sempre attivo iscritto a `…/log` (Node-RED, Telegraf con InfluxDB, `mosquitto_sub` su file); per la sola archiviazione il syslog resta più diretto. Va scritto nel testo di aiuto della sezione e nella documentazione.

---

## 4. Configurazione e Web UI

Il broker è un servizio comune a due usi indipendenti, lo stato dell'UPS e i log, ciascuno con il suo interruttore (decisione del 2026-12-08).

- **Scheda "MQTT"** nel menu, subito dopo "NUT Server" (entrambe portano i dati dell'UPS ai client):
  - dati del broker: host, porta (predefinita 1883), utente, password, topic base; **nessun interruttore generale**;
  - "Publish UPS state" sì/no, intervallo di pubblicazione e, dalla fase 3, autodiscovery sì/no (§2);
  - stato della connessione con lo schema `link-status` del syslog: badge Connected / Connecting / Error / Idle, broker, messaggi pubblicati e falliti, ultimo errore. Con entrambi gli usi spenti: "Idle: nothing to publish";
  - avviso come quello del syslog: la connessione non è cifrata (§5);
  - API `GET`/`POST /api/mqtt`, con `guarded()` (ADR 0009). La password va gestita come le credenziali NUT: salvata, mai rimandata in chiaro dalla API.
- **System Logs → Remote logging → sezione "MQTT"**, accanto a "Syslog" (le uscite sono pari, ADR 0012):
  - "Send to MQTT" sì/no, livello minimo, righe al secondo, topic `…/log` in sola lettura;
  - statistiche delle sole righe di log: inviate, scartate dal limite, perse a broker non pronto;
  - senza broker configurato: campi disattivati, nota "Broker not configured" e link alla scheda MQTT;
  - impostazioni in `/api/logging` e nel namespace NVS `logout`, come il syslog: le due API non si sovrappongono.
- **Barra del System Log:** un chip "MQTT:" accanto a "Syslog:", visibile solo con "Send to MQTT" acceso. Da verificare su smartphone con il layout di US-167.
- **Regola di avvio:** il client `esp-mqtt` parte solo se almeno un uso è acceso e si ferma quando si spengono entrambi, come coda e task dei log con US-151. Chi non usa MQTT non paga né lo stack del task né la connessione.
- **Modalità AP:** la scheda MQTT resta visibile, con lo stato "not connected" (non c'è una LAN da cui raggiungere il broker).
- Stato della connessione al broker anche nel System Log, con righe `[MQTT]`.

---

## 5. Risorse e rischi

- **Memoria:** il task di `esp-mqtt` usa circa 6 KB di stack, più piccoli buffer di ingresso e uscita. Il minimo di heap su connessione e pubblicazione va misurato nella spec (US-156, `[DIAG] Heap`).
- **Solo MQTT in chiaro (decisione del 2026-12-08).** La scheda si connette al broker su TCP senza TLS (`mqtt://`, porta predefinita 1883).
  - La specifica MQTT (OASIS 3.1.1 e 5.0) non impone il TLS e lo lascia al trasporto; IANA assegna 1883 al chiaro e 8883 al TLS. Nelle installazioni in LAN (Mosquitto, add-on di Home Assistant) il chiaro con utente e password è la configurazione più diffusa.
  - US-155 ha tolto il TLS dalla scheda perché una sessione occupava circa 70 KB di SRAM, e indicava il log MQTT tra le funzioni a cui lasciare quella memoria. Rimetterlo per MQTT annullerebbe quel risparmio.
  - Coerente con [ADR 0012](../adr/0012-remote-log-outputs.md): il syslog è UDP in chiaro, con un avviso nella Web UI. Anche il server NUT (porta 3493) è in chiaro.
  - **Rischio accettato:** chi sta sulla LAN può leggere la password del broker, lo stato dell'UPS e i log, compresi gli username dei login falliti. Mitigazioni: avviso nella pagina MQTT; nella documentazione, un utente dedicato sul broker con ACL limitate al topic della scheda e il broker non esposto su internet.
  - **Fuori ambito:** il TLS. Si riprende solo su richiesta, eventualmente sulle schede con PSRAM.
- **Broker irraggiungibile:** la riconnessione è automatica, ma va limitata la crescita della coda dei messaggi in uscita.
- **Comandi via MQTT:** tecnicamente basta una subscribe che chiama `executeCommand()`, ma significa poter spegnere l'UPS da un broker spesso non protetto. Da tenere fuori dalle prime fasi; se si fa, disattivato di default e con le stesse protezioni dei comandi della Web UI. Con i comandi chiunque sulla LAN potrebbe falsificare un messaggio: la decisione sul solo chiaro va rivalutata prima di questa fase.

---

## 6. Test

- **Nativi:** costruzione di topic e payload, filtro e limite di frequenza dei log, rilevamento del cambio di `ups.status`.
- **Web UI:** Playwright per la nuova scheda di configurazione.
- **Manuale:** prova con un broker Mosquitto (porta 1883, con utente e password) e con l'autodiscovery di Home Assistant.

---

## 7. Fasi proposte

1. Log via MQTT (issue #69): scheda MQTT con i dati del broker e lo stato della connessione, Last Will, sezione MQTT in Remote logging con filtro e limite di frequenza. US-168, implementata: modulo `mqtt` nella mappa di [ADR 0010](../adr/0010-modular-architecture-and-board-profiles.md), uscita dei log in [ADR 0012](../adr/0012-remote-log-outputs.md).
2. Pubblicazione dello stato (periodica e al cambio di `ups.status`), con "Publish UPS state" nella scheda MQTT. US-169.
3. Autodiscovery di Home Assistant. US-170: dispositivo e sensori in Home Assistant dalla sezione "UPS state" della scheda MQTT, rimossi allo spegnimento ([ADR 0012](../adr/0012-remote-log-outputs.md)).
4. Comandi via MQTT (opzionale, da valutare per la sicurezza: richiede di rivalutare il TLS, §5).

Lavoro medio-piccolo: ogni fase è una US indipendente.
