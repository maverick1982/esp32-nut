// US-169 mockup: fake data, simulated saves and navigation. Not production code, no network calls.
//
// Shape assumed for the mockup (the plan decides the real one): GET /api/mqtt from US-168 gains
//   ups_state: { enabled, interval_s, last_published_s_ago | null, ups_connected, status, variables }
// and "uses" gains { id: "ups_state", on }. POST answers 400 {"error","field"} like the broker form.
//
// URL parameters (used by the device frames): embed=1, state=<id>, scroll=<element id>, menu=open

const DEVICE = 'ESP32-S3-A1B2C3';
const DEF_TOPIC = `esp32-nut/${DEVICE}`;
const $ = (id) => document.getElementById(id);

// Connection state -> badge class, dot class, label (same colours as the Network page and US-168)
const LOOK = {
    idle:       { badge: 'idle',       dot: 'off',     text: 'Idle' },
    connecting: { badge: 'connecting', dot: 'warning', text: 'Connecting' },
    connected:  { badge: 'connected',  dot: 'success', text: 'Connected' }
};

const NO_BROKER = { host: '', port: 1883, user: '', passSet: false, topic: DEF_TOPIC };
const BROKER = { host: '192.168.1.10', port: 1883, user: 'esp32nut', passSet: true, topic: DEF_TOPIC };
const UPS_OFF = { on: false, interval: 30 };
const UPS_ON = { on: true, interval: 30 };

// ups: 'ok' | 'down' | 'stale'; last: seconds since the last state publish (null = never)
const STATES = {
    'off':       { broker: BROKER, logOn: false, ups: UPS_OFF, link: 'ok', client: 'idle', last: null, published: 0 },
    'on':        { broker: BROKER, logOn: true, ups: UPS_ON, link: 'ok', client: 'connected', last: 12, published: 1514 },
    'on-only':   { broker: BROKER, logOn: false, ups: UPS_ON, link: 'ok', client: 'connected', last: 4, published: 231 },
    'ups-down':  { broker: BROKER, logOn: false, ups: UPS_ON, link: 'down', client: 'connected', last: 197, published: 231 },
    'ups-stale': { broker: BROKER, logOn: false, ups: UPS_ON, link: 'stale', client: 'connected', last: 95, published: 231, staleFor: 95 },
    'nobroker':  { broker: NO_BROKER, logOn: false, ups: UPS_OFF, link: 'ok', client: 'idle', last: null, published: null },
    'invalid':   { broker: BROKER, logOn: false, ups: UPS_OFF, link: 'ok', client: 'idle', last: null, published: 0,
                   typed: '5' },
    'api400':    { broker: BROKER, logOn: false, ups: UPS_OFF, link: 'ok', client: 'idle', last: null, published: 0,
                   typed: '30', apiError: 'Publish interval must be 10 to 3600 seconds (rejected by the board)' }
};

const NOTES = {
    'off': 'Dopo l\'aggiornamento: broker configurato, <b>Publish UPS state</b> spento (default), logs spenti. Badge <b>Off</b>, Last published "never", "Used by: none", client MQTT Idle. Accendi lo switch e premi <b>Save UPS state</b>: il client parte (Connecting → Connected) anche con i log spenti e il primo stato esce subito.',
    'on': 'Il caso della demo: logs e stato UPS accesi. "Used by" mostra <b>entrambi</b> gli usi, ciascuno con il link a dove si accende. <b>Last published</b> conta i secondi e torna a "just now" a ogni intervallo (30 s), con un breve lampo della cella.',
    'on-only': 'Indipendenza: solo lo stato UPS acceso, Send to MQTT spento. Il client resta Connected perché c\'è un uso attivo. Spegnendo lo stato UPS il client pubblica <code>offline</code> e si ferma.',
    'ups-down': 'UPS staccato: badge <b>No UPS</b> (ambra), <code>ups_connected</code> = false, Status e Variables vuoti, Last published si ferma all\'ultimo stato inviato. Nota sotto la griglia con il testo della spec.',
    'ups-stale': 'Dati scaduti (UPS che non risponde): stessa nota di "UPS disconnected" con il motivo. <b>Ipotesi del mockup</b>: dati scaduti = <code>ups_connected</code> false e nessuno stato pubblicato; lo decide il piano.',
    'nobroker': 'Nessun broker: la griglia di stato è sostituita dalla nota "Broker not configured" con il bottone che scorre al form <b>Broker</b> della stessa scheda (come la sezione MQTT di Remote logging). Switch, campo e Save disattivati; i topic restano visibili.',
    'invalid': 'Controllo lato client su Save UPS state: intervallo fuori da 10–3600. Campo rosso + avviso sopra il bottone, niente richiesta al firmware.',
    'api400': 'Il firmware rifiuta il salvataggio con 400 <code>{"error","field"}</code>: il testo va nella stessa casella e il campo indicato da <code>field</code> diventa rosso.',
    'devices': 'Frame live della stessa pagina (<code>?embed=1</code>) a 390px, layout US-167. La griglia di stato diventa una riga per campo (regole già in <code>bundle.css</code>); i topic, lunghi, vanno etichetta sopra e valore sotto, con i flag retained/QoS su una riga propria. Il form usa le regole di <code>.rlog-form</code>: campo e bottone a tutta larghezza.'
};

const VARS = 47;
const STATUS_NOW = 'OL CHRG';

// ---------- Model ----------
let S = null;          // current scenario (deep copy)
let connectTimer = null;
let ticker = null;
const resultTimers = {};

function clone(o) { return JSON.parse(JSON.stringify(o)); }
function hasBroker() { return S.broker.host !== ''; }
function needsClient() { return hasBroker() && (S.logOn || S.ups.on); }
function publishing() { return S.ups.on && hasBroker() && S.client === 'connected' && S.link === 'ok'; }

function setKV(id, value, cls) {
    const el = $(id);
    el.textContent = value === null ? '—' : value;
    el.classList.toggle('na', value === null);
    el.classList.toggle('bad', cls === 'bad');
}

function setBadge(badgeId, look) {
    const b = $(badgeId);
    b.className = `link-badge ${look.badge}`;
    b.querySelector('.status-indicator').className = `status-indicator ${look.dot}`;
    b.querySelector('.badge-text').textContent = look.text;
}

function setProblem(boxId, textId, html, kind) {
    const box = $(boxId);
    box.hidden = !html;
    box.classList.toggle('warn', kind === 'warn');
    $(textId).innerHTML = html || '';
}

function ago(s) {
    if (s === null) return 'never';
    if (s < 3) return 'just now';
    if (s < 60) return `${s} s ago`;
    if (s < 3600) return `${Math.floor(s / 60)} min ago`;
    return `${Math.floor(s / 3600)} h ago`;
}

// ---------- Connection block (US-168) ----------
function renderConnection() {
    const state = needsClient() ? S.client : 'idle';
    const look = LOOK[state];
    setBadge('mqtt-badge', look);
    $('mqtt-badge-sub').textContent = state === 'idle' ? 'nothing to publish' : '';
    setKV('mqtt-broker', hasBroker() ? `${S.broker.host}:${S.broker.port}` : null);
    setKV('mqtt-published', S.published === null ? null : String(S.published));
    setKV('mqtt-failed', S.published === null ? null : '0');

    if (state === 'connecting') {
        setProblem('mqtt-problem', 'mqtt-problem-text',
            `Waiting for the broker at <strong>${S.broker.host}:${S.broker.port}</strong>.`, 'warn');
    } else {
        setProblem('mqtt-problem', 'mqtt-problem-text', '');
    }

    // "Used by": one entry per use that is on, each with a link to where it is switched on
    const uses = [];
    const dot = `<span class="status-indicator ${look.dot} steady"></span>`;
    if (hasBroker() && S.logOn) {
        uses.push(`<span class="mqtt-use">${dot}<span>Logs (<button type="button" class="inline-link" data-goto="mqtt-log-section">System Logs → Remote logging</button>)</span></span>`);
    }
    if (hasBroker() && S.ups.on) {
        uses.push(`<span class="mqtt-use">${dot}<span>UPS state (<button type="button" class="inline-link" data-goto="mqtt-state-section">below</button>)</span></span>`);
    }
    $('mqtt-uses-list').innerHTML = uses.length ? uses.join('') : '<span class="none">none</span>';
}

// ---------- Broker form (US-168, only what the mockup needs) ----------
function fillBrokerForm() {
    const b = S.broker;
    $('mqtt-host').value = b.host;
    $('mqtt-port').value = String(b.port);
    $('mqtt-username').value = b.user;
    $('mqtt-password').value = '';
    $('mqtt-base-topic').value = b.topic;
    $('mqtt-password-state').textContent = b.passSet ? 'Password saved. Leave empty to keep it.' : 'No password set.';
    ['f-mqtt-host', 'f-mqtt-port', 'f-mqtt-base-topic'].forEach(id => $(id).classList.remove('invalid'));
    $('mqtt-error').hidden = true;
    updateTopics();
}

function updateTopics() {
    const host = $('mqtt-host').value;
    const topic = $('mqtt-base-topic').value;
    $('mqtt-host-count').textContent = `${host.length}/63`;
    $('mqtt-base-topic-count').textContent = `${topic.length}/64`;
    const base = topic || DEF_TOPIC;
    $('mqtt-topic-av').textContent = `${base}/availability`;
    $('mqtt-topic-log').textContent = `${base}/log`;
}

// The UPS state topics follow the saved base topic, not the one being typed
function renderStateTopics() {
    const base = S.broker.topic;
    $('mqtt-state-topic-status').textContent = `${base}/status`;
    $('mqtt-state-topic-state').textContent = `${base}/state`;
    $('mqtt-state-topic-connected').textContent = `${base}/ups_connected`;
}

const HOST_RE = /^[A-Za-z0-9](?:[A-Za-z0-9.-]{0,61}[A-Za-z0-9])?$/;

function validateBroker() {
    const host = $('mqtt-host').value.trim();
    const port = $('mqtt-port').value.trim();
    const topic = $('mqtt-base-topic').value.trim();
    if (!host) return { field: 'f-mqtt-host', text: 'Host required' };
    if (!HOST_RE.test(host)) return { field: 'f-mqtt-host', text: 'Host must be an IP address or a host name' };
    const p = Number(port);
    if (!/^\d+$/.test(port) || p < 1 || p > 65535) return { field: 'f-mqtt-port', text: 'Port must be 1 to 65535' };
    if (!topic) return { field: 'f-mqtt-base-topic', text: 'Base topic required' };
    if (/[+#]/.test(topic)) return { field: 'f-mqtt-base-topic', text: 'Base topic cannot contain + or #' };
    return null;
}

function showError(boxId, textId, err) {
    if (err.field) $(err.field).classList.add('invalid');
    $(textId).textContent = err.text;
    $(boxId).hidden = false;
}

function showResult(id, text) {
    const el = $(id);
    clearTimeout(resultTimers[id]);
    el.className = 'cmd-result success';
    el.textContent = text;
    resultTimers[id] = setTimeout(() => el.classList.add('fade'), 3500);
}

$('mqtt-form').addEventListener('submit', (e) => {
    e.preventDefault();
    ['f-mqtt-host', 'f-mqtt-port', 'f-mqtt-base-topic'].forEach(id => $(id).classList.remove('invalid'));
    $('mqtt-error').hidden = true;
    const err = validateBroker();
    if (err) { showError('mqtt-error', 'mqtt-error-text', err); return; }
    S.broker = {
        host: $('mqtt-host').value.trim(),
        port: Number($('mqtt-port').value.trim()),
        user: $('mqtt-username').value.trim(),
        passSet: S.broker.passSet || $('mqtt-password').value !== '',
        topic: $('mqtt-base-topic').value.trim()
    };
    if (S.published === null) S.published = 0;
    fillBrokerForm();
    showResult('mqtt-result', '✓ Saved, applied without a restart');
    restartClient();
});

['mqtt-host', 'mqtt-base-topic', 'mqtt-port'].forEach(id => $(id).addEventListener('input', () => {
    $(`f-${id}`).classList.remove('invalid');
    $('mqtt-error').hidden = true;
    updateTopics();
}));

$('toggle-mqtt-password').addEventListener('click', () => {
    const input = $('mqtt-password');
    const show = input.type === 'password';
    input.type = show ? 'text' : 'password';
    $('toggle-mqtt-password').setAttribute('aria-label', show ? 'Hide password' : 'Show password');
});

// ---------- US-169: UPS state section ----------
function stateLook() {
    if (!S.ups.on) return { look: { badge: 'idle', dot: 'off', text: 'Off' }, sub: 'not publishing' };
    if (S.client === 'connecting') {
        return { look: { badge: 'connecting', dot: 'warning', text: 'Waiting for broker' }, sub: `${S.broker.host}:${S.broker.port}` };
    }
    if (S.link === 'down') return { look: { badge: 'connecting', dot: 'warning', text: 'No UPS' }, sub: 'nothing to publish' };
    if (S.link === 'stale') return { look: { badge: 'connecting', dot: 'warning', text: 'Stale data' }, sub: 'nothing to publish' };
    return { look: { badge: 'connected', dot: 'success', text: 'Publishing' }, sub: `every ${S.ups.interval} s and on each status change` };
}

function renderState() {
    const broker = hasBroker();

    // No broker: note instead of the status grid, form disabled
    $('mqtt-state-nobroker').hidden = broker;
    $('mqtt-state-status').hidden = !broker;
    const form = $('mqtt-state-form');
    form.classList.toggle('is-disabled', !broker);
    $('mqtt-state-row').classList.toggle('is-disabled', !broker);
    form.querySelectorAll('input, button').forEach(el => { el.disabled = !broker; });

    const { look, sub } = stateLook();
    setBadge('mqtt-state-badge', look);
    $('mqtt-state-badge-sub').textContent = sub;

    renderLast();
    const live = S.ups.on && S.client === 'connected';
    setKV('mqtt-state-connected', live ? String(S.link === 'ok') : null, live && S.link !== 'ok' ? 'bad' : '');
    setKV('mqtt-state-now', publishing() ? STATUS_NOW : null);
    setKV('mqtt-state-vars', publishing() ? String(VARS) : null);
    setKV('mqtt-state-every', `${S.ups.interval} s`);

    if (S.ups.on && S.link === 'down') {
        setProblem('mqtt-state-problem', 'mqtt-state-problem-text',
            'UPS not connected: <strong>ups_connected</strong> is false, no state published.', 'warn');
    } else if (S.ups.on && S.link === 'stale') {
        setProblem('mqtt-state-problem', 'mqtt-state-problem-text',
            `UPS data stale (no answer for ${S.staleFor} s): <strong>ups_connected</strong> is false, no state published.`, 'warn');
    } else if (S.ups.on && S.client === 'connecting') {
        setProblem('mqtt-state-problem', 'mqtt-state-problem-text',
            `Waiting for the broker at <strong>${S.broker.host}:${S.broker.port}</strong>. The state is published as soon as it connects.`, 'warn');
    } else {
        setProblem('mqtt-state-problem', 'mqtt-state-problem-text', '');
    }
    renderStateTopics();
}

function renderLast() {
    $('mqtt-state-last').textContent = ago(S.last);
    $('mqtt-state-last').parentElement.classList.toggle('na', S.last === null);
    let sub = '';
    if (S.last !== null && S.link === 'ok') sub = `${STATUS_NOW} · ${VARS} variables`;
    if (S.last !== null && S.link !== 'ok') sub = 'before the UPS was lost';
    $('mqtt-state-last-sub').textContent = sub;
}

function fillStateForm(typed) {
    $('mqtt-state-on').checked = S.ups.on;
    setOnLabel(S.ups.on);
    $('mqtt-state-interval').value = typed ?? String(S.ups.interval);
    $('f-mqtt-state-interval').classList.remove('invalid');
    $('mqtt-state-error').hidden = true;
}

function setOnLabel(on) {
    $('mqtt-state-on-state').textContent = on ? 'On' : 'Off';
    $('mqtt-state-on-state').classList.toggle('on', on);
}

function validateInterval() {
    const v = $('mqtt-state-interval').value.trim();
    const n = Number(v);
    if (!/^\d+$/.test(v) || n < 10 || n > 3600) {
        return { field: 'f-mqtt-state-interval', text: 'Publish interval must be 10 to 3600 seconds' };
    }
    return null;
}

$('mqtt-state-on').addEventListener('change', () => setOnLabel($('mqtt-state-on').checked));

$('mqtt-state-interval').addEventListener('input', () => {
    $('f-mqtt-state-interval').classList.remove('invalid');
    $('mqtt-state-error').hidden = true;
});

$('mqtt-state-form').addEventListener('submit', (e) => {
    e.preventDefault();
    $('f-mqtt-state-interval').classList.remove('invalid');
    $('mqtt-state-error').hidden = true;
    const err = validateInterval();
    if (err) { showError('mqtt-state-error', 'mqtt-state-error-text', err); return; }
    const wasOn = S.ups.on;
    S.ups = { on: $('mqtt-state-on').checked, interval: Number($('mqtt-state-interval').value.trim()) };
    showResult('mqtt-state-result', '✓ Saved, applied without a restart');
    if (wasOn !== S.ups.on) restartClient(); else renderAll();
});

// ---------- System Logs: Send to MQTT (reduced) ----------
function fillLogForm() {
    $('mqtt-log-on').checked = S.logOn;
    $('mqtt-log-on-state').textContent = S.logOn ? 'On' : 'Off';
    $('mqtt-log-on-state').classList.toggle('on', S.logOn);
    const broker = hasBroker();
    $('mqtt-log-row').classList.toggle('is-disabled', !broker);
    $('mqtt-log-form').querySelectorAll('input, button').forEach(el => { el.disabled = !broker; });
}

$('mqtt-log-on').addEventListener('change', () => {
    const on = $('mqtt-log-on').checked;
    $('mqtt-log-on-state').textContent = on ? 'On' : 'Off';
    $('mqtt-log-on-state').classList.toggle('on', on);
});

$('mqtt-log-form').addEventListener('submit', (e) => {
    e.preventDefault();
    const wasOn = S.logOn;
    S.logOn = $('mqtt-log-on').checked;
    showResult('mqtt-log-result', '✓ Saved, applied without a restart');
    if (wasOn !== S.logOn) restartClient(); else renderAll();
});

// ---------- Simulated client ----------
// With at least one use on it connects after a short delay; with none it publishes offline and stops.
// The first UPS state goes out as soon as the client is connected.
function restartClient() {
    clearTimeout(connectTimer);
    if (!needsClient()) {
        S.client = 'idle';
        renderAll();
        return;
    }
    if (S.client === 'connected') {
        if (S.ups.on && S.last === null && S.link === 'ok') publishNow();
        renderAll();
        return;
    }
    S.client = 'connecting';
    renderAll();
    connectTimer = setTimeout(() => {
        S.client = 'connected';
        S.published = (S.published || 0) + 1;   // "online" on the availability topic
        if (S.ups.on && S.link === 'ok') publishNow();
        renderAll();
    }, 1400);
}

// status + state + ups_connected
function publishNow() {
    S.last = 0;
    S.published = (S.published || 0) + 3;
    const cell = $('mqtt-state-last-cell');
    cell.classList.remove('just-published');
    void cell.offsetWidth;
    cell.classList.add('just-published');
}

function tick() {
    if (!S || S.last === null) return;
    if (!(S.ups.on && S.client === 'connected')) return;
    S.last += 1;
    if (publishing() && S.last >= S.ups.interval) {
        publishNow();
        renderConnection();
    }
    renderLast();
}

// ---------- Rendering, tabs, navigation ----------
function renderSidebar() {
    const ups = { ok: ['success', 'UPS: Online'], down: ['danger', 'UPS: Not connected'], stale: ['warning', 'UPS: No answer'] }[S.link];
    $('ind-ups').className = `status-indicator ${ups[0]}`;
    $('bar-ind-ups').className = `status-indicator ${ups[0]}`;
    $('lbl-ups').textContent = ups[1];
}

function renderAll() {
    renderConnection();
    renderState();
    renderSidebar();
    fillLogForm();
}

const tabs = document.querySelectorAll('.tab');
function showTab(target) {
    tabs.forEach(t => t.classList.toggle('active', t.dataset.target === target));
    const known = target === 'mqtt' || target === 'logs';
    $('content-mqtt').classList.toggle('active', target === 'mqtt');
    $('content-logs').classList.toggle('active', target === 'logs');
    $('content-other').classList.toggle('active', !known);
    const tab = [...tabs].find(t => t.dataset.target === target);
    $('page-title').textContent = tab ? tab.textContent.trim() : '';
    setMenuOpen(false, false);
}

function scrollToSection(id) {
    const el = $(id);
    el.scrollIntoView({ behavior: 'smooth', block: 'start' });
    el.focus({ preventScroll: true });
}

tabs.forEach(tab => tab.addEventListener('click', () => showTab(tab.dataset.target)));

const SECTION_TAB = { 'mqtt-log-section': 'logs', 'mqtt-state-section': 'mqtt', 'mqtt-broker-section': 'mqtt' };
document.addEventListener('click', (e) => {
    const go = e.target.closest('[data-goto]');
    if (!go) return;
    const where = go.dataset.goto;
    if (SECTION_TAB[where]) {
        showTab(SECTION_TAB[where]);
        requestAnimationFrame(() => scrollToSection(where));
    } else {
        showTab(where);
    }
});

// Mobile menu (US-167 behaviour)
const sidebar = document.querySelector('.sidebar');
const toggle = $('menu-toggle');
const menu = $('sidebar-menu');
function setMenuOpen(open, restoreFocus) {
    sidebar.classList.toggle('menu-open', open);
    toggle.setAttribute('aria-expanded', open ? 'true' : 'false');
    if (!open && restoreFocus) toggle.focus();
}
toggle.addEventListener('click', () => {
    const open = !sidebar.classList.contains('menu-open');
    setMenuOpen(open, !open);
});
document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && sidebar.classList.contains('menu-open')) setMenuOpen(false, true);
});
document.addEventListener('pointerdown', (e) => {
    if (!sidebar.classList.contains('menu-open')) return;
    if (menu.contains(e.target) || toggle.contains(e.target)) return;
    setMenuOpen(false, false);
});

// ---------- Mockup state switcher ----------
function loadState(id) {
    document.querySelectorAll('.mock-switcher button').forEach(b => b.classList.toggle('on', b.dataset.state === id));
    $('mock-note').innerHTML = NOTES[id] || '';
    const devices = id === 'devices';
    $('device-stage').hidden = !devices;
    $('app').hidden = devices;
    clearInterval(ticker);
    if (devices) {
        document.querySelectorAll('#device-stage iframe[data-src]').forEach(f => {
            if (!f.src) f.src = f.dataset.src;
        });
        return;
    }
    clearTimeout(connectTimer);
    S = clone(STATES[id]);
    fillBrokerForm();
    fillStateForm(S.typed);
    renderAll();
    showTab('mqtt');
    if (S.apiError) {
        showError('mqtt-state-error', 'mqtt-state-error-text', { field: 'f-mqtt-state-interval', text: S.apiError });
    } else if (S.typed) {
        const err = validateInterval();
        if (err) showError('mqtt-state-error', 'mqtt-state-error-text', err);
    }
    ticker = setInterval(tick, 1000);
}

document.querySelectorAll('.mock-switcher button').forEach(b =>
    b.addEventListener('click', () => loadState(b.dataset.state)));

const params = new URLSearchParams(location.search);
if (params.get('embed') === '1') document.body.classList.add('mock-embed');
const first = params.get('state');
loadState(first && (STATES[first] || first === 'devices') ? first : 'off');
// Scroll only the content area: scrollIntoView would also scroll the parent page of the device frames
if (params.get('scroll')) requestAnimationFrame(() => {
    const area = document.querySelector('.content-area');
    const target = $(params.get('scroll'));
    area.scrollTop = target.getBoundingClientRect().top - area.getBoundingClientRect().top + area.scrollTop - 12;
});
if (params.get('menu') === 'open') setMenuOpen(true, false);
