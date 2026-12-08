---
type: concept
title: "Wake-on-LAN al ritorno della corrente"
description: "Analisi preliminare di una funzione che riaccende con Wake-on-LAN i dispositivi spenti durante un'interruzione, confrontata con il comportamento previsto da NUT."
tags: [wake-on-lan, power-race, shutdown, nut, proposta]
status: draft
date: 2026-12-08
---

# Wake-on-LAN al ritorno della corrente

Questo documento raccoglie l'analisi preliminare di una funzione proposta: inviare un magic
packet Wake-on-LAN (WoL) a un elenco di dispositivi configurati dall'utente quando la corrente
torna dopo un'interruzione che ne ha causato lo spegnimento (tipicamente per batteria scarica).
Lo scopo è spegnere un server o un altro dispositivo prima che l'UPS tolga l'uscita e
riaccenderlo al ritorno della rete.

Il documento non è una spec: nessuna decisione è stata presa e nessuna US è stata scritta.

## 1. Il problema: la power race

Lo scenario che la funzione risolve è il seguente:

1. manca la corrente; il server si spegne su LB (o dopo un timer del suo client NUT);
2. la corrente torna **prima** che l'UPS tolga l'uscita;
3. il server non ha mai perso l'alimentazione, quindi l'impostazione del BIOS
   "Restore on AC power loss" non interviene e il server resta spento.

NUT risolve questo caso solo se l'upsmon primary comanda all'UPS uno spegnimento con ritorno
(sezione 3). Con l'ESP32 come `upsd` remoto la configurazione è rara: i NAS (Synology, QNAP,
TrueNAS) operano come secondary e non lo fanno. Uno script WoL in `NOTIFYCMD` su un altro host
non è una soluzione, perché anche quell'host è spento. L'ESP32 è invece il primo dispositivo a
tornare attivo, è sempre acceso e conosce lo stato dell'UPS.

## 2. ESP32 alimentato dallo stesso UPS

Nell'installazione tipica (e in quella di test) l'ESP32 è alimentato dall'UPS che monitora e si
spegne quando l'UPS toglie l'uscita. La logica deve quindi sopravvivere allo spegnimento della
scheda. Si distinguono due percorsi.

### 2.1 Percorso A: la corrente torna prima del taglio (power race)

- L'ESP32 resta acceso e osserva direttamente la transizione OB → OL.
- I dispositivi spenti dal proprio client NUT non hanno perso l'alimentazione: il BIOS non li
  riaccende.
- Il WoL è la soluzione adatta e affidabile: la scheda di rete è in S5 con l'alimentazione di
  standby attiva.

### 2.2 Percorso B: l'UPS toglie l'uscita

Il taglio avviene per batteria esaurita o per un comando di spegnimento.

- L'ESP32 si spegne insieme al carico e riparte quando l'UPS riaccende l'uscita; al boot non
  conserva memoria dell'evento.
- Serve un flag persistito in NVS **prima** dello spegnimento: quando l'interruzione supera la
  soglia configurata, o al più tardi su LB. Una scrittura per interruzione: l'usura della flash è
  trascurabile.
- Al boot, con il flag presente, la sequenza prevista è:
  1. attesa dell'enumerazione dell'UPS e di dati validi;
  2. attesa della rete (DHCP, router e switch che ripartono);
  3. verifica delle condizioni: stato OL, ritardo trascorso, carica minima della batteria;
  4. invio con più tentativi;
  5. cancellazione del flag.
- I tempi si misurano con timer monotoni e non con l'orologio di sistema: dopo il boot l'ora NTP
  può non essere ancora disponibile.
- In questo percorso il WoL è meno affidabile: dopo una perdita completa di alimentazione (G3)
  molte schede di rete non si risvegliano, in funzione di ErP/EuP e delle impostazioni del BIOS.
  Lo strumento principale resta "Restore on AC power loss"; il WoL è una rete di sicurezza (un
  magic packet inviato a una macchina già accesa viene ignorato).

### 2.3 Una sola macchina a stati

Una macchina a stati con il flag persistito copre entrambi i percorsi: nel percorso A il flag
viene scritto e cancellato senza riavvio. Il flag distingue inoltre il boot successivo a
un'interruzione da un reset manuale o da un aggiornamento OTA.

## 3. Comportamento previsto da NUT

### 3.1 Fatti dalla documentazione upstream

Fonti: `nut_repo/docs/config-notes.txt` (sezioni "Shutdown design" e "Testing shutdowns"),
`nut_repo/docs/FAQ.txt`, `nut_repo/docs/man/usbhid-ups.txt`.

1. L'upsmon primary rileva lo stato critico (OB + LB) e imposta **FSD**. Il flag non può essere
   rimosso senza riavviare `upsd`, per scelta di progetto: *"If we do take the first step in
   critical mode, then we intend to go all the way"*.
2. I secondary vedono FSD, generano `NOTIFY_SHUTDOWN`, attendono `FINALDELAY` ed eseguono
   `SHUTDOWNCMD`. Il primary attende fino a `HOSTSYNC` secondi che si disconnettano.
3. Il primary scrive `POWERDOWNFLAG` ed esegue `SHUTDOWNCMD`; lo script di spegnimento del
   sistema trova il flag ed esegue `upsdrvctl shutdown`.
4. Il driver comanda all'UPS lo spegnimento con ritorno: uscita spenta dopo `offdelay` (default
   20 s) e riaccesa dopo `ondelay` (default 30 s) se la rete è presente
   (`usbhid-ups.txt`, opzioni `offdelay` e `ondelay`).
5. L'UPS quindi **spegne e riaccende sempre il carico**, anche se la corrente è già tornata: è
   il meccanismo con cui NUT elimina la power race.
6. La riaccensione delle macchine è delegata all'hardware: BIOS impostato su "always power on"
   invece di "last state" (FAQ, "Everything works perfectly during the shutdown, and the UPS
   comes back on, but my system stays off").
7. Per gli UPS che non possono togliere l'uscita con la rete presente (contact closure), la FAQ
   suggerisce di far seguire a `upsdrvctl shutdown` uno `sleep` e un `reboot` (FAQ, "I'm facing
   a power race").
8. Alcuni UPS mantengono l'uscita spenta, o ripristinano FSD, finché la batteria non ha una
   carica sufficiente a sostenere un nuovo spegnimento (avvertenza in "Shutdown design").

NUT non prevede il Wake-on-LAN: il suo modello è il ciclo di alimentazione forzato seguito dalla
riaccensione automatica da BIOS.

### 3.2 Fatti dal codice di esp32-nut

- In NUT il driver risiede sul primary, che esegue il passo 4. In esp32-nut il driver risiede
  sull'ESP32: un upsmon primary remoto non può eseguire `upsdrvctl shutdown`.
- `NUTServer` non gestisce il comando FSD e non tiene traccia dei login: `NUMLOGINS` restituisce
  sempre 0 ("telemetry only", `lib/NUTServer/src/NUTServer.cpp`).
- `shutdown.return` esiste come INSTCMD (`lib/USBHostUPS/src/UpsCommands.h`), ma solo per gli
  UPS che lo espongono (nella issue #23 uno Smart-UPS non lo esponeva).

### 3.3 Ipotesi da verificare

Per la maggior parte delle installazioni i passi 1 e 4 non avvengono: i client si spengono su
LB, l'UPS prosegue fino all'esaurimento della batteria e, se la corrente torna prima, si
verifica la power race con i server che restano spenti. È lo spazio coperto dal WoL.

## 4. Requisiti emersi

### 4.1 Condizione di attivazione

- Non limitare l'attivazione a LB: molti NAS si spengono dopo N minuti a batteria, ben prima di
  LB. Condizione proposta: interruzione (OB) di durata superiore a una soglia configurabile, con
  LB come caso particolare. Un trigger più ampio non ha costi, perché un magic packet a una
  macchina accesa viene ignorato.
- L'ESP32 non sa quali client si sono effettivamente spenti (nessun tracciamento dei login).

### 4.2 Condizioni prima dell'invio

- Ritardo dopo il ritorno in OL: la rete (router, switch) sta ripartendo e la corrente può
  essere instabile.
- Carica minima della batteria, sul modello di `battery.charge.restart` / `ups.start.battery`,
  per evitare cicli di accensione e spegnimento in caso di nuova interruzione.
- Annullamento se l'UPS torna OB durante l'attesa.
- Più invii distanziati (UDP senza conferma); facoltativo un ritardo per dispositivo, per
  stabilire un ordine di accensione (per esempio il NAS prima dell'hypervisor).

### 4.3 Vincoli tecnici da documentare all'utente

- Il magic packet è un broadcast di livello 2: il dispositivo deve trovarsi nella stessa subnet.
  Il broadcast diretto verso altre subnet è in genere bloccato.
- Con il Wi-Fi alcuni access point filtrano i broadcast (client isolation, reti guest); con
  Ethernet il problema non si pone.
- Il dispositivo deve essere predisposto: WoL abilitato nel BIOS (wake da S5) e nel sistema
  operativo (su Linux `ethtool` può azzerarlo allo spegnimento).
- WoL e "Restore on AC power loss" sono complementari: il primo copre il percorso A, il secondo
  il percorso B.

## 5. Collocazione nell'architettura

- **ADR 0010**: compatibile. La logica di decisione è una macchina a stati senza dipendenze
  hardware (attesa, condizioni, tentativi, annullamento, flag persistito) con test nativi; l'invio
  UDP è un adapter sottile nel modulo di rete; la configurazione è uno store NVS sul modello degli
  altri `*_store`; lo stato dell'UPS (`ups.status`, `battery.charge`) arriva dall'interfaccia
  consumer, senza tipi HID.
- **ADR 0003**: non contraddetto, perché il comportamento dei driver non cambia. La funzione non
  esiste in NUT upstream: va motivata con un ADR breve o almeno nella spec.
- **ADR 0009**: configurazione e pulsante di invio manuale protetti da autenticazione, per non
  esporre un generatore di broadcast.
- Ogni invio e ogni annullamento registrati nel System Log; configurazione inclusa nell'export
  diagnostico.

## 6. Ambito ipotizzato

### 6.1 Prima versione

- Elenco di 8–16 dispositivi: nome, MAC, indirizzo di broadcast (default: broadcast della
  subnet), porta (default 9), ritardo.
- Condizioni globali: durata minima dell'interruzione, ritardo dopo OL, carica minima.
- Pulsante "Invia ora" per ogni dispositivo, per verificare la predisposizione prima di un
  blackout reale.
- System Log ed export diagnostico.

### 6.2 Evoluzioni

- Verifica dopo l'invio con ping (`esp_ping` di ESP-IDF) e nuovi tentativi se il dispositivo
  non risponde.

## 7. Alternativa conforme a NUT (fuori ambito)

L'ESP32 potrebbe eseguire il passo 4 di NUT: nello stato critico, attendere lo spegnimento dei
client e inviare `shutdown.return` all'UPS. La soluzione è più fedele a NUT (ADR 0003), ma è più
ampia e delicata:

- richiede che l'UPS supporti il comando;
- toglie l'alimentazione anche a dispositivi che non sono client NUT (per esempio il router);
- per un comportamento completo richiederebbe anche la gestione di FSD nel server.

Valutazione attuale: procedere con il WoL come funzione autonoma, perché copre il percorso A con
qualsiasi UPS, e considerare il ciclo con `shutdown.return` come eventuale US separata. Insieme
coprirebbero entrambi i percorsi: ciclo di alimentazione e BIOS per il percorso B, WoL per il
percorso A e per le macchine senza "Restore on AC power loss".

## 8. Questioni aperte

- Conferma della condizione di attivazione "interruzione oltre X secondi" invece di "solo LB".
- Verifica con ping nella prima versione o in una successiva.
- Opportunità di un ADR dedicato.
