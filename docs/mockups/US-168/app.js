// US-168 mockup: fake data, simulated saves and navigation. Not production code, no network calls.
//
// Shapes assumed for the mockup (the plan decides the real ones):
//   GET /api/mqtt (guarded, ADR 0009; the password never comes back)
//     { host, port, username, password_set, base_topic,
//       status: { state: "idle"|"connecting"|"connected"|"error", reason: "no_use"|"ap"|"",
//                 published, failed, last_error },
//       uses: [{ id: "logs", on }] }
//   GET /api/logging, new "mqtt" object next to "syslog" (namespace logout, ADR 0012)
//     { mqtt: { enabled, level, rate, topic, status: { sent, limited, dropped } } }
//
// URL parameters (used by the device frames): embed=1, state=<id>, scroll=mqtt-section, menu=open

const DEVICE = 'ESP32-S3-A1B2C3';
const DEF_TOPIC = `esp32-nut/${DEVICE}`;
const $ = (id) => document.getElementById(id);

// Connection state -> badge class, dot class, label (same colours as the Network page)
const LOOK = {
    idle:       { badge: 'idle',       dot: 'off',     text: 'Idle' },
    connecting: { badge: 'connecting', dot: 'warning', text: 'Connecting' },
    connected:  { badge: 'connected',  dot: 'success', text: 'Connected' },
    error:      { badge: 'down',       dot: 'danger',  text: 'Error' }
};

const NO_BROKER = { host: '', port: 1883, user: '', passSet: false, topic: DEF_TOPIC };
const BROKER = { host: '192.168.1.10', port: 1883, user: 'esp32nut', passSet: true, topic: DEF_TOPIC };
const LOG_OFF = { on: false, level: 'info', rate: 10 };
const LOG_ON = { on: true, level: 'info', rate: 10 };
const AUTH_ERR = 'Connection refused: bad username or password';

const STATES = {
    'tab-empty': {
        tab: 'mqtt', broker: NO_BROKER, log: LOG_OFF,
        st: { state: 'idle', reason: 'no_use', published: null, failed: null }
    },
    'tab-idle': {
        tab: 'mqtt', broker: BROKER, log: LOG_OFF,
        st: { state: 'idle', reason: 'no_use', published: 0, failed: 0 }
    },
    'tab-connecting': {
        tab: 'mqtt', broker: BROKER, log: LOG_ON,
        st: { state: 'connecting', published: 0, failed: 0,
              warn: 'Waiting for the broker at <strong>192.168.1.10:1883</strong>. Log lines that do not fit in the queue meanwhile are counted as Dropped (not ready).' },
        stats: { sent: 0, limited: 0, dropped: 4 }
    },
    'tab-connected': {
        tab: 'mqtt', broker: BROKER, log: LOG_ON,
        st: { state: 'connected', published: 1285, failed: 0 },
        stats: { sent: 1184, limited: 3, dropped: 0 }
    },
    'tab-error': {
        tab: 'mqtt', broker: BROKER, log: LOG_ON,
        st: { state: 'error', published: 1285, failed: 17, error: AUTH_ERR },
        stats: { sent: 1184, limited: 3, dropped: 212 }
    },
    'tab-ap': {
        tab: 'mqtt', broker: BROKER, log: LOG_ON, ap: true,
        st: { state: 'idle', reason: 'ap', published: 0, failed: 0 },
        stats: { sent: 0, limited: 0, dropped: 0 }
    },
    'tab-invalid': {
        tab: 'mqtt', broker: BROKER, log: LOG_OFF,
        st: { state: 'idle', reason: 'no_use', published: 0, failed: 0 },
        typed: { topic: 'esp32-nut/#' }
    },
    'logs-on': {
        tab: 'logs', broker: BROKER, log: LOG_ON,
        st: { state: 'connected', published: 1285, failed: 0 },
        stats: { sent: 1184, limited: 3, dropped: 0 }
    },
    'logs-error': {
        tab: 'logs', broker: BROKER, log: { on: true, level: 'warn', rate: 10 },
        st: { state: 'error', published: 1285, failed: 17, error: AUTH_ERR },
        stats: { sent: 1184, limited: 3, dropped: 212 }
    },
    'logs-off': {
        tab: 'logs', broker: BROKER, log: LOG_OFF,
        st: { state: 'idle', reason: 'no_use', published: 0, failed: 0 }
    },
    'logs-nobroker': {
        tab: 'logs', broker: NO_BROKER, log: LOG_OFF,
        st: { state: 'idle', reason: 'no_use', published: null, failed: null }
    }
};

const NOTES = {
    'tab-empty': 'Dopo il flash: nessun broker. Badge <b>Idle</b> con "nothing to publish", Broker "—", "Used by: none". Topic base già compilato con il <code>device_id</code>. Prova a salvare con Host vuoto (errore) o con un host valido: lo stato resta Idle finché nessun uso è acceso.',
    'tab-idle': 'Broker salvato ma nessun uso acceso: <b>Idle · nothing to publish</b>, nessun client MQTT attivo (nessun task). La password non torna mai dall\'API: il campo è vuoto e il testo sotto dice "Password saved. Leave empty to keep it." come per NUT.',
    'tab-connecting': '<b>Connecting</b> (ambra, pulsa come la sidebar): Send to MQTT acceso, broker non ancora raggiunto. L\'avviso ambra sotto la griglia spiega cosa succede alle righe nel frattempo.',
    'tab-connected': 'Il caso della demo: <b>Connected</b>, Published comprende <code>online</code> sul topic availability più le righe di log. "Used by" porta alla sezione MQTT di Remote logging (clic sul link).',
    'tab-error': '<b>Error</b> (rosso): il broker rifiuta utente o password. "Last error" sotto la griglia; la riconnessione è automatica. UPS e client NUT continuano a funzionare. Failed conta i publish non riusciti.',
    'tab-ap': 'Modalità AP: la scheda MQTT resta visibile, badge <b>Idle</b> con "not connected (access point mode)". Il form resta modificabile (le impostazioni si applicano quando la scheda torna sulla rete).',
    'tab-invalid': 'Controllo lato client su Save Broker: topic base con un jolly (<code>#</code>). Campo rosso + avviso sopra il bottone; la stessa casella mostra i 400 <code>{"error"}</code> dell\'API (host vuoto o troppo lungo, porta fuori da 1–65535, topic vuoto/lungo/con + o #).',
    'logs-on': 'System Logs con Send to MQTT acceso: chip <b>MQTT: Connected</b> accanto a "Syslog: Active → …" (testo breve: l\'indirizzo del broker è nella scheda MQTT). Clic sul chip: scorre alla sezione MQTT. La sezione Syslog è ridotta al solo stato in questo mockup.',
    'logs-error': 'Broker che rifiuta la scheda: chip <b>MQTT: Error</b> (tooltip = ultimo errore), badge rispecchiato nella sezione, righe contate in Dropped (not ready). La riga <code>[MQTT]</code> nel terminale va al syslog ma non a MQTT, una volta per periodo di errore.',
    'logs-off': 'Send to MQTT spento: il chip non c\'è, il badge della sezione dice Idle · nothing to publish e le statistiche sono vuote. Accendi lo switch e premi Save MQTT: il chip compare (Connecting, poi Connected).',
    'logs-nobroker': 'Nessun broker: la griglia di stato è sostituita dalla nota "Broker not configured — set it in the MQTT tab" con il bottone che apre la scheda; switch, select, campo e Save disattivati.',
    'devices': 'Frame live della stessa pagina (<code>?embed=1</code>). Desktop: i due chip stanno a sinistra accanto ad Auto-refresh, sulla stessa riga. A 390px (layout US-167, barra con hamburger) la toolbar è una colonna con le regole già in <code>bundle.css</code>: Auto-refresh, Syslog e MQTT una riga ciascuno (+44px rispetto a oggi), bottoni due per riga. Nessuna regola mobile nuova: il chip MQTT ha il testo corto apposta. L\'ultimo frame mostra MQTT nel menu, subito dopo NUT Server.'
};

// ---------- Terminal (fake System Log) ----------
const LINES = [
    ['INFO', '[NET] Wi-Fi connected to HomeNetwork, IP 192.168.1.126'],
    ['INFO', '[USB] UPS attached: Eaton 3S 700 (0463:FFFF)'],
    ['INFO', '[NUT] Server listening on port 3493'],
    ['INFO', '[SYSLOG] Sending to 192.168.1.10:514'],
    ['INFO', "[AUTH] Login succeeded for user 'admin' from 192.168.1.20"],
    ['WARN', '[MQTT] Settings changed: send logs on, level INFO, 10 lines/s'],
    ['INFO', '[MQTT] Connected to 192.168.1.10:1883 as ESP32-S3-A1B2C3'],
    ['WARN', "[AUTH] Login failed for user 'root' from 192.168.1.33"],
    ['INFO', '[UPS] Status OL CHRG, battery 100%']
];
const LINE_MQTT_ERR = ['WARN', '[MQTT] Connection refused by 192.168.1.10:1883: bad username or password, retrying'];

let clock = 0;
function addLine(level, msg) {
    const out = $('terminal-output');
    const row = document.createElement('div');
    row.className = 'terminal-line';
    clock += 7;
    const t = new Date(Date.UTC(2026, 11, 8, 13, 20, clock)).toISOString().slice(11, 19);
    const cls = level === 'WARN' ? 'warn' : (level === 'ERROR' ? 'err' : 'info');
    row.innerHTML = `<span class="terminal-time">[${t}]</span> <span class="terminal-level-${cls}">[${level}]</span> <span class="terminal-msg"></span>`;
    row.querySelector('.terminal-msg').textContent = msg;
    out.appendChild(row);
    out.scrollTop = out.scrollHeight;
}

// ---------- Model ----------
let S = null;          // current scenario (deep copy)
let connectTimer = null;
const resultTimers = {};

function clone(o) { return JSON.parse(JSON.stringify(o)); }
function hasBroker() { return S.broker.host !== ''; }
function topicLog() { return `${S.broker.topic}/log`; }
function num(v) { return v === null || v === undefined ? null : String(v); }

function setKV(id, value) {
    const el = $(id);
    el.textContent = value === null ? '—' : value;
    el.classList.toggle('na', value === null);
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

function idleReason() {
    if (S.ap) return 'not connected (access point mode)';
    return 'nothing to publish';
}

// ---------- MQTT tab ----------
function renderMqttTab() {
    const st = S.st;
    const look = LOOK[st.state];
    setBadge('mqtt-badge', look);
    let sub = '';
    if (st.state === 'idle') sub = idleReason();
    if (st.state === 'error') sub = 'retrying';
    $('mqtt-badge-sub').textContent = sub;

    setKV('mqtt-broker', hasBroker() ? `${S.broker.host}:${S.broker.port}` : null);
    setKV('mqtt-published', num(st.published));
    setKV('mqtt-failed', num(st.failed));
    $('mqtt-failed').style.color = st.failed > 0 ? 'var(--danger)' : '';

    if (st.error) setProblem('mqtt-problem', 'mqtt-problem-text', `Last error: <strong>${st.error}</strong>`);
    else if (st.warn) setProblem('mqtt-problem', 'mqtt-problem-text', st.warn, 'warn');
    else setProblem('mqtt-problem', 'mqtt-problem-text', '');

    const list = $('mqtt-uses-list');
    if (S.log.on && hasBroker()) {
        list.innerHTML = `<span class="mqtt-use"><span class="status-indicator ${look.dot} steady"></span>`
            + '<span>Logs (<button type="button" class="inline-link" data-goto="mqtt-section">System Logs → Remote logging</button>)</span></span>';
    } else {
        list.innerHTML = '<span class="none">none</span>';
    }

    // Wi-Fi label in the sidebar follows the AP scenario
    $('ind-wifi').className = `status-indicator ${S.ap ? 'info' : 'success'}`;
    $('bar-ind-wifi').className = `status-indicator ${S.ap ? 'info' : 'success'}`;
    $('lbl-wifi').textContent = S.ap ? 'Wi-Fi: Access point mode' : 'Wi-Fi: Connected';
}

function fillBrokerForm() {
    const b = S.broker;
    $('mqtt-host').value = b.host;
    $('mqtt-port').value = String(b.port);
    $('mqtt-user').value = b.user;
    $('mqtt-pass').value = '';
    $('mqtt-topic').value = (S.typed && S.typed.topic) || b.topic;
    $('mqtt-pass-state').textContent = b.passSet ? 'Password saved. Leave empty to keep it.' : 'No password set.';
    ['f-mqtt-host', 'f-mqtt-port', 'f-mqtt-topic'].forEach(id => $(id).classList.remove('invalid'));
    $('mqtt-error').hidden = true;
    updateCounters();
}

function updateCounters() {
    const host = $('mqtt-host').value;
    const topic = $('mqtt-topic').value;
    $('mqtt-host-count').textContent = `${host.length}/63`;
    $('mqtt-host-count').classList.toggle('full', host.length >= 63);
    $('mqtt-topic-count').textContent = `${topic.length}/64`;
    $('mqtt-topic-count').classList.toggle('full', topic.length >= 64);
    const base = topic || DEF_TOPIC;
    $('mqtt-topic-av').textContent = `${base}/availability`;
    $('mqtt-topic-log').textContent = `${base}/log`;
}

const HOST_RE = /^[A-Za-z0-9](?:[A-Za-z0-9.-]{0,61}[A-Za-z0-9])?$/;

function validateBroker() {
    const host = $('mqtt-host').value.trim();
    const port = $('mqtt-port').value.trim();
    const topic = $('mqtt-topic').value.trim();
    if (!host) return { field: 'f-mqtt-host', text: 'Host required' };
    if (host.length > 63) return { field: 'f-mqtt-host', text: 'Host too long (max 63 characters)' };
    if (!HOST_RE.test(host)) return { field: 'f-mqtt-host', text: 'Host must be an IP address or a host name' };
    const p = Number(port);
    if (!/^\d+$/.test(port) || p < 1 || p > 65535) return { field: 'f-mqtt-port', text: 'Port must be 1 to 65535' };
    if (!topic) return { field: 'f-mqtt-topic', text: 'Base topic required' };
    if (topic.length > 64) return { field: 'f-mqtt-topic', text: 'Base topic too long (max 64 characters)' };
    if (/[+#]/.test(topic)) return { field: 'f-mqtt-topic', text: 'Base topic cannot contain + or #' };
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

// Simulated client: with a use on it connects after a short delay; with none it stays Idle
function restartClient() {
    clearTimeout(connectTimer);
    if (!S.log.on || !hasBroker()) {
        S.st = { state: 'idle', reason: 'no_use', published: S.st.published ?? 0, failed: S.st.failed ?? 0 };
        S.stats = null;
        renderAll();
        return;
    }
    if (S.ap) { S.st = { ...S.st, state: 'idle', reason: 'ap' }; renderAll(); return; }
    S.st = { state: 'connecting', published: S.st.published ?? 0, failed: 0 };
    S.stats = S.stats || { sent: 0, limited: 0, dropped: 0 };
    renderAll();
    connectTimer = setTimeout(() => {
        S.st = { state: 'connected', published: (S.st.published || 0) + 1, failed: 0 };
        addLine('INFO', `[MQTT] Connected to ${S.broker.host}:${S.broker.port} as ${DEVICE}`);
        renderAll();
    }, 1400);
}

$('mqtt-form').addEventListener('submit', (e) => {
    e.preventDefault();
    ['f-mqtt-host', 'f-mqtt-port', 'f-mqtt-topic'].forEach(id => $(id).classList.remove('invalid'));
    $('mqtt-error').hidden = true;
    const err = validateBroker();
    if (err) { showError('mqtt-error', 'mqtt-error-text', err); return; }
    const typedPass = $('mqtt-pass').value;
    S.broker = {
        host: $('mqtt-host').value.trim(),
        port: Number($('mqtt-port').value.trim()),
        user: $('mqtt-user').value.trim(),
        passSet: S.broker.passSet || typedPass !== '',
        topic: $('mqtt-topic').value.trim()
    };
    S.typed = null;
    fillBrokerForm();
    addLine('WARN', `[MQTT] Broker changed: ${S.broker.host}:${S.broker.port}, topic ${S.broker.topic}`);
    showResult('mqtt-result', '✓ Saved, applied without a restart');
    restartClient();
});

['mqtt-host', 'mqtt-topic', 'mqtt-port'].forEach(id => $(id).addEventListener('input', () => {
    $(`f-${id}`).classList.remove('invalid');
    $('mqtt-error').hidden = true;
    updateCounters();
}));

$('toggle-mqtt-pass').addEventListener('click', () => {
    const input = $('mqtt-pass');
    const show = input.type === 'password';
    input.type = show ? 'text' : 'password';
    $('toggle-mqtt-pass').setAttribute('aria-label', show ? 'Hide password' : 'Show password');
});

// ---------- System Logs: chip and MQTT section ----------
function renderLogs() {
    const st = S.st;
    const look = LOOK[st.state];
    const broker = hasBroker();

    // Chip: only with Send to MQTT on
    const chip = $('mqtt-chip');
    chip.hidden = !(S.log.on && broker);
    $('mqtt-chip-dot').className = `status-indicator ${look.dot}`;
    const chipText = S.ap ? 'Not connected' : look.text;
    $('mqtt-chip-text').innerHTML = `<b>${chipText}</b>`;
    chip.title = st.error ? `Last error: ${st.error}` : 'MQTT log settings';

    // No broker: note instead of the status grid, form disabled
    $('mqtt-log-nobroker').hidden = broker;
    $('mqtt-log-status').hidden = !broker;
    const form = $('mqtt-log-form');
    form.classList.toggle('is-disabled', !broker);
    $('mqtt-log-row').classList.toggle('is-disabled', !broker);
    form.querySelectorAll('input, select, button').forEach(el => { el.disabled = !broker; });

    // Status grid (log stats only + the mirrored connection badge)
    setBadge('mqtt-log-badge', look);
    let sub = '';
    if (st.state === 'idle') sub = S.log.on ? idleReason() : 'nothing to publish';
    else sub = `${S.broker.host}:${S.broker.port}`;
    $('mqtt-log-badge-sub').textContent = sub;
    $('mqtt-log-topic').textContent = topicLog();
    const stats = S.log.on ? S.stats : null;
    setKV('mqtt-log-sent', stats ? String(stats.sent) : null);
    setKV('mqtt-log-limited', stats ? String(stats.limited) : null);
    setKV('mqtt-log-dropped', stats ? String(stats.dropped) : null);
    $('mqtt-log-dropped').classList.toggle('wait', !!stats && stats.dropped > 0);

    if (S.log.on && st.error) {
        setProblem('mqtt-log-problem', 'mqtt-log-problem-text',
            `<strong>${st.error}</strong>. Lines are counted in Dropped (not ready) until the broker accepts the board: check the user in the <button type="button" class="inline-link" data-goto="mqtt">MQTT tab</button>.`);
    } else if (S.log.on && st.state === 'connecting') {
        setProblem('mqtt-log-problem', 'mqtt-log-problem-text',
            `Waiting for the broker at <strong>${S.broker.host}:${S.broker.port}</strong>. Lines that do not fit in the queue are counted in Dropped (not ready).`, 'warn');
    } else {
        setProblem('mqtt-log-problem', 'mqtt-log-problem-text', '');
    }
}

function fillLogForm() {
    $('mqtt-log-on').checked = S.log.on;
    $('mqtt-log-on-state').textContent = S.log.on ? 'On' : 'Off';
    $('mqtt-log-on-state').classList.toggle('on', S.log.on);
    $('mqtt-log-level').value = S.log.level;
    $('mqtt-log-rate').value = String(S.log.rate);
    $('f-mqtt-log-rate').classList.remove('invalid');
    $('mqtt-log-error').hidden = true;
}

$('mqtt-log-on').addEventListener('change', () => {
    const on = $('mqtt-log-on').checked;
    $('mqtt-log-on-state').textContent = on ? 'On' : 'Off';
    $('mqtt-log-on-state').classList.toggle('on', on);
});

$('mqtt-log-form').addEventListener('submit', (e) => {
    e.preventDefault();
    $('f-mqtt-log-rate').classList.remove('invalid');
    $('mqtt-log-error').hidden = true;
    const rate = $('mqtt-log-rate').value.trim();
    const r = Number(rate);
    if (!/^\d+$/.test(rate) || r < 1 || r > 100) {
        showError('mqtt-log-error', 'mqtt-log-error-text', { field: 'f-mqtt-log-rate', text: 'Max lines per second must be 1 to 100' });
        return;
    }
    const wasOn = S.log.on;
    S.log = { on: $('mqtt-log-on').checked, level: $('mqtt-log-level').value, rate: r };
    addLine('WARN', `[MQTT] Settings changed: send logs ${S.log.on ? 'on' : 'off'}, level ${S.log.level.toUpperCase()}, ${r} lines/s`);
    if (wasOn && !S.log.on) addLine('INFO', '[MQTT] Published offline, client stopped (no use enabled)');
    showResult('mqtt-log-result', '✓ Saved, applied without a restart');
    if (wasOn !== S.log.on) restartClient(); else renderAll();
});

// ---------- Rendering, tabs, navigation ----------
function renderAll() {
    renderMqttTab();
    renderLogs();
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

document.addEventListener('click', (e) => {
    const go = e.target.closest('[data-goto]');
    if (!go) return;
    const where = go.dataset.goto;
    if (where === 'mqtt-section') { showTab('logs'); requestAnimationFrame(() => scrollToSection('mqtt-section')); }
    else showTab(where);
});

$('mqtt-chip').addEventListener('click', () => scrollToSection('mqtt-section'));
$('syslog-chip').addEventListener('click', () => scrollToSection('syslog-section'));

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
    if (devices) {
        document.querySelectorAll('#device-stage iframe[data-src]').forEach(f => {
            if (!f.src) f.src = f.dataset.src;
        });
        return;
    }
    clearTimeout(connectTimer);
    S = clone(STATES[id]);
    S.stats = S.stats || null;
    $('terminal-output').innerHTML = '';
    clock = 0;
    LINES.forEach(([lvl, msg]) => {
        if (!S.log.on && msg.startsWith('[MQTT]')) return;
        if (S.st.state !== 'connected' && msg.startsWith('[MQTT] Connected')) return;
        addLine(lvl, msg);
    });
    if (S.st.error) addLine(...LINE_MQTT_ERR);
    fillBrokerForm();
    fillLogForm();
    renderAll();
    showTab(S.tab);
    if (S.typed) {
        const err = validateBroker();
        if (err) showError('mqtt-error', 'mqtt-error-text', err);
    }
}

document.querySelectorAll('.mock-switcher button').forEach(b =>
    b.addEventListener('click', () => loadState(b.dataset.state)));

const params = new URLSearchParams(location.search);
if (params.get('embed') === '1') document.body.classList.add('mock-embed');
loadState(params.get('state') && (STATES[params.get('state')] || params.get('state') === 'devices') ? params.get('state') : 'tab-empty');
// Scroll only the content area: scrollIntoView would also scroll the parent page of the device frames
if (params.get('scroll')) requestAnimationFrame(() => {
    const area = document.querySelector('.content-area');
    const target = $(params.get('scroll'));
    area.scrollTop = target.getBoundingClientRect().top - area.getBoundingClientRect().top + area.scrollTop - 12;
});
if (params.get('menu') === 'open') setMenuOpen(true, false);
