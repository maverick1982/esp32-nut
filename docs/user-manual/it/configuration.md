---
title: "Configurazione Iniziale"
type: manual
tags: [user-manual]
---

# Configurazione Iniziale

Questo capitolo collega la scheda alla tua rete e protegge l'interfaccia web. I passaggi sono diversi tra le schede con Wi-Fi (ESP32-S3, Arduino Nano ESP32) e l'ESP32-P4 (solo Ethernet).

## ESP32-S3 e Nano ESP32: Configurazione del Wi-Fi

### 1. Avvia l'access point di configurazione

La scheda offre una sua rete Wi-Fi, l'**access point di configurazione**, per ricevere le impostazioni del tuo Wi-Fi.

- **Primo avvio:** senza impostazioni Wi-Fi salvate, l'access point parte **automaticamente**.
- **In seguito:** l'access point non parte mai da solo, nemmeno quando il segnale Wi-Fi si perde. Per avviarlo usa un **doppio reset**:
  1. alimenta la scheda;
  2. **entro 3 secondi**, togli l'alimentazione;
  3. ricollegala: la scheda parte in modalità access point.

Poi, da un telefono o da un computer:

1. collegati alla rete Wi-Fi **`NUT_ESP32_Config`**;
2. inserisci la password **`12345678`**.

### 2. Apri la pagina di configurazione

Di solito si apre da sola una pagina di captive portal. Se non succede, apri un browser e vai su `http://192.168.4.1`.

In modalità access point l'interfaccia web è aperta **senza login** e dà accesso completo (credenziali, impostazioni, OTA, comandi dell'UPS). Tieni breve la sessione in access point.

### 3. Inserisci la tua rete Wi-Fi

1. Apri la pagina **Network**.
2. In **Connection Setup**, scrivi il nome della tua rete Wi-Fi in **Network Name (SSID)** e la sua password in **Security Key**.
3. Premi **Initialize Connection**. La scheda salva le impostazioni e si riavvia sulla tua rete.

Quando più access point hanno lo stesso nome di rete (sistemi mesh, ripetitori), la scheda si collega a quello con il segnale più forte, anche quando si ricollega.

Se il nome o la password sono sbagliati, la scheda non torna da sola in modalità access point: usa di nuovo il doppio reset.

Con impostazioni valide salvate, la scheda esce da sola dalla modalità access point quando nessun dispositivo è collegato da 10 minuti. Finché un dispositivo resta collegato, resta in modalità access point.

> [!NOTE]
> Mentre è in modalità access point la scheda non è sulla tua rete di casa, quindi Home Assistant e gli altri client NUT non la raggiungono. Con impostazioni valide il server NUT resta attivo, ma solo per i dispositivi collegati all'access point.

### 4. Trova la scheda in rete

La scheda riceve l'indirizzo dal router (DHCP). Nella tabella DHCP del router compare come **`esp32-nut-xxxxxx`** (gli ultimi 3 byte del suo indirizzo MAC), o con il nome host che scegli dopo nella pagina **Network**. Per trovarla sempre allo stesso indirizzo, riservane uno per il suo indirizzo MAC nel router.

## ESP32-S3: Ethernet via Cavo con un W5500

Con un modulo W5500 collegato alla scheda, o una scheda che lo ha integrato (vedi [Requisiti Hardware](hardware.md#esp32-s3-ethernet-con-un-modulo-w5500)), la scheda può usare il cavo al posto del Wi-Fi. Il modulo è spento di default.

1. Configura prima il Wi-Fi, o resta collegato all'access point di configurazione. Anche una scheda nuova con W5500 integrato parte in modalità access point.
2. Nella pagina **Network**, sezione **Ethernet module (W5500)**, attiva **Use a W5500 module**.
3. Inserisci i GPIO di SCK, MOSI, MISO e CS, e di INT e RST se sono collegati. I valori in grigio (SCK 12, MOSI 11, MISO 13, CS 10, INT 9, RST 14) sono solo un esempio per un modulo esterno.
4. Scegli il collegamento da usare (**Link to use**):
   - **Automatic** (il default): Ethernet quando il cavo ha il collegamento e riceve un indirizzo, altrimenti Wi-Fi. Se scolleghi il cavo, la scheda passa al Wi-Fi entro 30 s, e torna all'Ethernet quando lo ricolleghi. Se il cavo ha il collegamento ma il router non gli dà un indirizzo, la scheda resta sul Wi-Fi e riprova il cavo quando lo ricolleghi, o dopo 5 minuti. Il passaggio richiede una rete Wi-Fi configurata: non va mai verso l'access point né da esso.
   - **Ethernet:** solo cavo. Senza cavo la scheda resta fuori rete e lo scrive nel System Log.
   - **Wi-Fi:** solo Wi-Fi, il W5500 non viene usato.
5. Premi **Save W5500 settings**. La scheda si riavvia.

Da sapere:

- **Pin sbagliati non ti chiudono fuori.** Se il W5500 non risponde, la scheda parte in Wi-Fi in tutte le modalità (o in modalità access point se il Wi-Fi non è configurato), e il System Log e la sezione W5500 dicono perché. Il doppio reset avvia sempre l'access point.
- **Stesso indirizzo sui due collegamenti.** Il W5500 usa l'indirizzo MAC del Wi-Fi, quindi il router vede un solo dispositivo e gli dà lo stesso indirizzo via cavo e via Wi-Fi: una sola prenotazione DHCP li copre entrambi. La scheda non tiene mai un indirizzo su tutti e due insieme: tornando all'Ethernet spegne prima il Wi-Fi, quindi resta fuori rete per qualche secondo.
- **Dopo un passaggio** il server NUT chiude le sessioni aperte, così Home Assistant e `upsmon` si ricollegano subito. Nome host, impostazioni NUT, syslog e NTP valgono per entrambi i collegamenti.

## ESP32-P4: Configurazione dell'Ethernet

Non ci sono access point né configurazione Wi-Fi:

1. collega il cavo Ethernet. Senza cavo la scheda non ha alcuna rete e aspetta il collegamento (il log seriale ripete `No Ethernet link for N s` ogni minuto);
2. trova la scheda nella tabella DHCP del router come **`esp32-nut-xxxxxx`**;
3. apri il suo indirizzo nel browser e prosegui con il login web qui sotto.

Il server NUT parte con le impostazioni predefinite: nome UPS `ups` e nessuna credenziale NUT, quindi i client NUT leggono i dati ma non possono eseguire comandi finché non le imposti (vedi [Impostazioni del Server NUT](#impostazioni-del-server-nut)).

## Login dell'Interfaccia Web

L'interfaccia web è protetta da nome utente e password.

### Crea le credenziali

La prima visita all'interfaccia web dalla tua rete mostra solo il modulo **Create credentials**. Chi le crea per primo diventa l'amministratore, quindi fallo subito dopo l'installazione.

- **Nome utente:** da 1 a 32 caratteri stampabili.
- **Password:** da 8 a 64 byte. I caratteri ASCII semplici occupano 1 byte ciascuno, le lettere accentate e le emoji da 2 a 4.

La password viene salvata come hash PBKDF2-SHA256 con salt, mai in chiaro.

### Sessioni

- Ogni pagina e ogni API richiedono il login, aggiornamenti del firmware compresi.
- Una sessione termina dopo 30 minuti senza richieste e a ogni riavvio. Una pagina aperta continua a interrogare la scheda, quindi resta collegata finché è aperta.
- Spunta **Remember me** quando accedi per restare collegato 30 giorni dall'ultima visita, anche dopo riavvii e aggiornamenti del firmware: ogni visita li rinnova. Si possono ricordare al massimo 8 dispositivi: accedere da un 9° scollega il più vecchio.
- **Log out** nella barra laterale scollega questo dispositivo. **Log out of all devices** chiude tutte le sessioni, comprese quelle ricordate.
- Dopo 5 password sbagliate di fila, ogni tentativo successivo attende 1 s, poi 2, 4… fino a 60 s. Non c'è un blocco permanente, e il server NUT continua a funzionare.

> [!WARNING]
> L'interfaccia web è servita in HTTP semplice: le password viaggiano in chiaro sulla rete. Usala su una rete fidata e non riutilizzare una password che usi altrove.

### Cambia le credenziali

Apri la pagina **Web Login**, inserisci la password attuale e il nuovo nome utente e la nuova password, poi premi **Save credentials**. Il salvataggio scollega tutti gli altri dispositivi; questo resta collegato.

Le credenziali web sono separate dalle credenziali NUT (pagina **NUT Server**): cambiarne una non cambia l'altra.

### Password dimenticata

Il link **Forgot your password?** sotto il modulo di accesso mostra i passaggi per la tua scheda.

**ESP32-S3 e Nano ESP32 (schede con Wi-Fi):**

1. Usa il doppio reset per avviare l'access point `NUT_ESP32_Config`.
2. Collegati, apri l'interfaccia web e vai alla pagina **Web Login**.
3. Imposta le nuove credenziali con **Reset credentials**: la password attuale non serve. Tutte le sessioni vengono chiuse.
4. Riavvia la scheda per tornare sulla tua rete. Ci torna anche da sola 10 minuti dopo che l'ultimo dispositivo si è scollegato dall'access point.

**ESP32-P4 (senza Wi-Fi):** un doppio reset (spegni e riaccendi entro 3 secondi) apre una finestra di 10 minuti. Ricarica la pagina di accesso in quella finestra: ti permette di creare nuove credenziali senza la password attuale. Se nessuno le sostituisce, le credenziali attuali continuano a funzionare.

Entrare in modalità access point non cancella le credenziali web, e cambiare solo le impostazioni Wi-Fi le conserva.

## Impostazioni del Server NUT

Apri la pagina **NUT Server** per impostare ciò che i client NUT usano per collegarsi:

- **UPS Name:** il nome con cui i client indicano l'UPS (predefinito `ups`), come in `upsc ups@192.168.1.50`. Non può essere vuoto e accetta caratteri stampabili senza spazi, `"`, `\`, `#` e `@`.
- **Username** e **Password:** le credenziali NUT. Sono facoltative, e vanno insieme.
  - **Senza**, i client NUT leggono tutti i valori, ma non possono eseguire comandi né cambiare le impostazioni dell'UPS: ricevono `ERR ACCESS-DENIED`, come `upsd` di NUT quando `upsd.users` non ha utenti. La pagina lo segnala.
  - **Con**, un client che accede con queste credenziali può eseguire comandi e cambiare impostazioni (`upscmd`, `upsrw`, azioni di Home Assistant).

Premi **Save Credentials**. Le impostazioni si applicano subito, senza riavvio: quando cambiano il nome UPS o le credenziali, la scheda chiude le sessioni NUT aperte e i client accedono di nuovo con i nuovi valori. Per tenere la password salvata, lascia vuoto **Password**. **Remove NUT credentials** le cancella entrambe dopo una conferma.

---

Prossimo passo: un giro dell'[Interfaccia Web](web-interface.md), o vai direttamente all'[Integrazione Client](integration.md).
