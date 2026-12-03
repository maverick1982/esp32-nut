---
title: "Integrazione Client NUT"
type: manual
tags: [user-manual]
---

# Integrazione Client NUT

Quando la scheda è sulla tua rete e legge l'UPS, funziona come un server NUT (`upsd`) con il suo driver (`usbhid-ups`, o `nutdrv_qx` per un UPS Q\*). Qualsiasi client NUT può usarla.

## Parametri di Connessione

- **Host:** l'indirizzo IP della scheda, o il suo nome host se la tua rete lo risolve. La pagina **Network** mostra l'indirizzo.
- **Porta:** `3493`, la porta standard di NUT.
- **Nome UPS:** l'**UPS Name** della pagina NUT Server (predefinito `ups`), non il modello dell'UPS.
- **Username / Password:** le credenziali NUT della pagina NUT Server. La lettura dei dati funziona senza; comandi e modifiche delle impostazioni le richiedono, e senza credenziali NUT sulla scheda vengono rifiutati per tutti i client (`ERR ACCESS-DENIED`).

Possono essere collegati fino a **8 client NUT** contemporaneamente. Oltre, una nuova connessione viene rifiutata e il System Log mostra quali indirizzi occupano le connessioni. Un client che sparisce senza chiudere la connessione libera il suo posto dopo circa 90 secondi.

Quando cambiano il nome UPS o le credenziali NUT, o una scheda con W5500 passa tra cavo e Wi-Fi, la scheda chiude le sessioni NUT aperte così i client si ricollegano subito.

## Home Assistant

1. Vai su **Impostazioni → Dispositivi e servizi**.
2. Premi **Aggiungi integrazione** e cerca **Network UPS Tools (NUT)**.
3. Inserisci l'indirizzo della scheda e la porta `3493`.
4. Inserisci username e password NUT, se li hai impostati.
5. Conferma: Home Assistant trova l'UPS e crea i suoi sensori (batteria, carico, tensioni, stato…).

I comandi dell'UPS (test della batteria, cicalino, spegnimento, …) sono disponibili come azioni di Home Assistant solo quando le credenziali NUT sono impostate sulla scheda e nell'integrazione.

> [!TIP]
> Home Assistant identifica l'UPS dal produttore, dal modello e dal numero di serie. Se sostituisci l'UPS e vuoi conservare lo stesso dispositivo e il suo storico, imposta `ups.mfr`, `ups.model` e `ups.serial` come [variabili personalizzate](web-interface.md#custom-variables).

## Linux: upsc, upscmd, upsrw

Installa gli strumenti client di NUT (per esempio `sudo apt install nut-client`), poi usa `<nome ups>@<indirizzo>`:

```bash
# Tutte le variabili
upsc ups@192.168.1.50

# Comandi supportati dall'UPS, poi eseguine uno
upscmd -l ups@192.168.1.50
upscmd -u admin ups@192.168.1.50 test.battery.start.quick

# Variabili scrivibili, poi cambiane una
upsrw ups@192.168.1.50
upsrw -s battery.charge.low=20 -u admin ups@192.168.1.50
```

## Linux: upsmon (Spegnimento Automatico di un Computer)

Per spegnere un computer quando la batteria si scarica, aggiungi la scheda a `upsmon.conf` su quel computer:

```
MONITOR ups@192.168.1.50 1 admin latuapassword secondary
```

Username e password NUT sono quelli della pagina NUT Server.

Se nessun client NUT deve gestire lo spegnimento, la scheda può spegnere da sola l'UPS a batteria scarica: vedi [Automatic shutdown](web-interface.md#automatic-shutdown). Se l'UPS segnala la batteria scarica nel momento sbagliato, vedi [ignorelb](web-interface.md#ignore-the-ups-low-battery-ignorelb).

## Quando l'UPS Non Risponde

Quando l'UPS si stacca per un momento dalla porta USB e torna lo stesso UPS, la scheda continua a servire gli ultimi valori nel frattempo, come fa NUT mentre il suo driver si ricollega: fino a 5 secondi in attesa dell'UPS, e al massimo 30 secondi in tutto. Lo stesso succede durante un ciclo di alimentazione della porta USB avviato dalla scheda.

Quando la scheda non ha dati aggiornati dall'UPS oltre questi limiti (UPS scollegato, un UPS diverso collegato, collegamento USB in recupero), i client NUT ricevono `ERR DATA-STALE`, come con NUT. Home Assistant mostra i sensori come *Non disponibile* finché i dati non tornano.
