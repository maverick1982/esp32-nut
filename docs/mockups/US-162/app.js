// US-162 mockup: fake data + simulated validation, save and restart. Not production code.
// The Wi-Fi / Ethernet / W5500 / Hostname sections are the v1.20.0 page; only the Static IP section is new.

const $ = (id) => document.getElementById(id);
const q = (sel) => document.querySelector(sel);

// ---------- Fake board data ----------
const HOSTNAME = 'esp32-nut-56d784';
const WIFI_DHCP = { ip: '192.168.1.126', gateway: '192.168.1.1' };
const W5500_PINS = { sck: 12, mosi: 11, miso: 13, cs: 10, irq: 9, rst: 14 };

// network.static_ip of GET /api/config ("" = not set). Values of the issue #170 demonstration.
const NONE = { enabled: false, ip: '', mask: '', gateway: '', dns1: '', dns2: '' };
const DEMO = { enabled: true, ip: '192.168.1.50', mask: '255.255.255.0', gateway: '192.168.1.254', dns1: '1.1.1.1', dns2: '8.8.8.8' };
const DEMO_OFF = { ...DEMO, enabled: false };

// API key -> input id suffix and label used in the messages
const FIELDS = ['ip', 'mask', 'gateway', 'dns1', 'dns2'];
const ID = { ip: 'address', mask: 'mask', gateway: 'gateway', dns1: 'dns1', dns2: 'dns2' };
const LABEL = { ip: 'IP address', mask: 'Subnet mask', gateway: 'Gateway', dns1: 'Primary DNS', dns2: 'Secondary DNS' };
const REQUIRED = ['ip', 'mask', 'gateway', 'dns1'];

// saved = what the GET returns; typed = what the user has in the form; show = UI situation
const STATES = {
    dhcp:       { saved: NONE },
    dhcp_kept:  { saved: DEMO_OFF },
    static:     { saved: DEMO },
    errors:     { saved: NONE, typedOn: true, typed: { ip: '192.168.2.50', mask: '255.255.255.0', gateway: '192.168.1.254', dns1: '1.1.1', dns2: '' }, show: 'validate' },
    api_error:  { saved: NONE, typedOn: true, typed: { ip: '192.168.1.50', mask: '255.255.255.254', gateway: '192.168.1.254', dns1: '1.1.1.1', dns2: '8.8.8.8' },
                  show: 'api', api: { field: 'mask', error: 'Subnet mask: /31 is outside the allowed range /1-/30' } },
    unchanged:  { saved: DEMO, show: 'unchanged' },
    restarting: { saved: NONE, typedOn: true, typed: DEMO, show: 'restart' },
    to_dhcp:    { saved: DEMO, typedOff: true, show: 'restart' },
    eth:        { saved: DEMO, eth: true },
    ap:         { saved: DEMO, ap: true }
};

const NOTES = {
    dhcp: 'Default: switch <b>off</b>, the board uses DHCP as today. The section sits after W5500 and before Hostname; the tag in the header shows the <b>saved</b> mode (DHCP / Static). Fields disabled and empty. Turn the switch on, type the values and press Save to try the flow (validation runs live in this mockup).',
    dhcp_kept: 'Static IP turned off and saved earlier: <code>network.static_ip.enabled:false</code> with the values kept. The fields show them disabled and dimmed; turning the switch on brings them back ready to save.',
    static: 'Saved static IP (issue #170 demonstration values). Tag <b>Static</b>; the Wi-Fi status above shows the static address and <b>DHCP: Off</b>. The subnet line under the address fields is computed in the page from IP + mask.',
    errors: 'Client check on Save: one message under each wrong field (<code>.field-error</code> + <code>input.invalid</code>, the Web Login pattern), no alert, focus on the first. Here: IP outside the gateway\'s subnet and an invalid primary DNS. Typing in a field clears its message. Try also a non-contiguous mask (255.255.0.255), /31, the broadcast, the network address or the gateway as IP.',
    api_error: 'The API repeats every check: a 400 <code>{"error":"Subnet mask: /31 is outside the allowed range /1-/30","field":"mask"}</code> shows in the red alert above the button, and <code>field</code> outlines the named input. (The client check is skipped in this state to show the alert; normally the page catches it first.) Same alert for "the board did not answer".',
    unchanged: 'Save with the values already saved: <code>restart:false</code>, the button says <b>No changes</b> for 2 s (frozen here; edit a field to reset). No restart.',
    restarting: 'DHCP -> static, <code>{"success":true,"restart":true}</code>: button <b>Saved</b> (green), switch and fields locked, sidebar <b>Restarting...</b>, 15 s countdown as Hostname. The board changes address, so the page opens the new one (<code>http://192.168.1.50</code>) instead of reloading the old URL.',
    to_dhcp: 'Static -> DHCP (switch off + Save): the POST sends <code>enabled:false</code>, the values stay saved. The new address is not known in advance: the message points to the router and the hostname.',
    eth: 'Ethernet is the active link (W5500 on): it stays on DHCP until US-163. The scope note turns amber and says so; the saved static IP is kept and applies when the board connects through Wi-Fi.',
    ap: 'Session opened by a double reset (access point): the static IP is ignored, not deleted. The page shows the saved values; the user corrects them or turns the switch off and saves. Without a save, the next normal restart uses them again.',
    mobile: 'Below 768px the five fields are in one column, the subnet line wraps, the button is full width. The phones are live and scrolled to the Static IP section.'
};

const RESTART_S = 15;
const NO_CHANGE_MS = 2000;
let timers = [];
let saved = NONE;
let ctx = {};               // { eth, ap }

function clearTimers() { timers.forEach(t => { clearTimeout(t); clearInterval(t); }); timers = []; }

// ---------- IPv4 helpers (same rules as the planned native-tested validator) ----------
const OCTET = '(25[0-5]|2[0-4]\\d|1\\d\\d|[1-9]?\\d)';
const IPV4 = new RegExp(`^${OCTET}\\.${OCTET}\\.${OCTET}\\.${OCTET}$`);

function parseIPv4(s) {
    if (!IPV4.test(s)) return null;
    return s.split('.').reduce((acc, o) => ((acc << 8) | Number(o)) >>> 0, 0);
}
const fmt = (n) => [24, 16, 8, 0].map(s => (n >>> s) & 255).join('.');

// Prefix length of a contiguous mask, -1 if not contiguous
function maskPrefix(m) {
    const inv = (~m) >>> 0;
    if (((inv & (inv + 1)) >>> 0) !== 0) return -1;
    let bits = 0;
    for (let v = inv; v; v >>>= 1) bits += v & 1;
    return 32 - bits;
}

// Returns { field: message } for every wrong field (empty object = valid)
function validate(v) {
    const err = {};
    REQUIRED.forEach(f => { if (v[f] === '') err[f] = 'Required'; });

    const ip = v.ip === '' ? null : parseIPv4(v.ip);
    const mask = v.mask === '' ? null : parseIPv4(v.mask);
    const gw = v.gateway === '' ? null : parseIPv4(v.gateway);
    if (v.ip !== '' && ip === null) err.ip = 'Not a valid IPv4 address';
    if (v.gateway !== '' && gw === null) err.gateway = 'Not a valid IPv4 address';

    let prefix = -1;
    if (v.mask !== '') {
        if (mask === null) err.mask = 'Not a valid mask, e.g. 255.255.255.0';
        else if ((prefix = maskPrefix(mask)) < 0) err.mask = 'Not contiguous: use a mask like 255.255.255.0';
        else if (prefix < 1 || prefix > 30) err.mask = 'Must be between /1 (128.0.0.0) and /30 (255.255.255.252)';
    }

    if (ip !== null && gw !== null && !err.mask && mask !== null) {
        const net = (ip & mask) >>> 0;
        const bcast = (net | (~mask >>> 0)) >>> 0;
        if (((gw & mask) >>> 0) !== net) err.ip = `Not in the gateway's subnet (${fmt((gw & mask) >>> 0)}/${prefix})`;
        else if (ip === net) err.ip = `This is the network address of ${fmt(net)}/${prefix}`;
        else if (ip === bcast) err.ip = `This is the broadcast address of ${fmt(net)}/${prefix}`;
        else if (ip === gw) err.ip = 'Same as the gateway';
    }

    ['dns1', 'dns2'].forEach(f => {
        if (v[f] === '') return;
        const d = parseIPv4(v[f]);
        if (d === null || d === 0 || d === 0xFFFFFFFF) err[f] = 'Not a valid DNS server address';
    });
    return err;
}

// ---------- Static IP section ----------
const form = $('static-ip-form');
const toggle = $('static-ip-enabled');
const btn = $('btn-static-ip');
const BTN_IDLE = btn.innerHTML;
const ICON_OK = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M20 6L9 17l-5-5"/></svg>';
const input = (f) => $('static-ip-' + ID[f]);
const errBox = (f) => $('err-static-ip-' + ID[f]);

function readValues() {
    const v = { enabled: toggle.checked };
    FIELDS.forEach(f => { v[f] = input(f).value.trim(); });
    return v;
}

function fillValues(v) {
    FIELDS.forEach(f => { input(f).value = v[f] || ''; });
    renderSubnet();
}

function setToggle(on) {
    toggle.checked = on;
    $('static-ip-state').textContent = on ? 'On' : 'Off';
    $('static-ip-state').classList.toggle('on', on);
    form.classList.toggle('is-off', !on);
    FIELDS.forEach(f => { input(f).disabled = !on; });
}

function setFieldError(f, msg, outlineOnly) {
    input(f).classList.toggle('invalid', !!msg);
    if (msg) input(f).setAttribute('aria-invalid', 'true'); else input(f).removeAttribute('aria-invalid');
    errBox(f).textContent = outlineOnly ? '' : (msg || '');
    errBox(f).hidden = !msg || outlineOnly;
}

function clearErrors() {
    FIELDS.forEach(f => setFieldError(f, null));
    $('static-ip-error').hidden = true;
}

function showFieldErrors(err) {
    FIELDS.forEach(f => setFieldError(f, err[f]));
}

function showApiError(api) {
    $('static-ip-error-text').textContent = api.error;
    $('static-ip-error').hidden = false;
    if (api.field) setFieldError(api.field, api.error, true);
}

// Subnet line: network/prefix, usable hosts, broadcast, gateway inside or not
function renderSubnet() {
    const box = $('static-ip-subnet');
    const ip = parseIPv4(input('ip').value.trim());
    const mask = parseIPv4(input('mask').value.trim());
    const prefix = mask === null ? -1 : maskPrefix(mask);
    if (ip === null || prefix < 1 || prefix > 30) {
        box.classList.add('is-empty');
        box.textContent = 'Enter the IP address and the mask to see the subnet.';
        return;
    }
    const net = (ip & mask) >>> 0;
    const bcast = (net | (~mask >>> 0)) >>> 0;
    const gw = parseIPv4(input('gateway').value.trim());
    let gwItem = '';
    if (gw !== null) {
        const inside = ((gw & mask) >>> 0) === net;
        gwItem = `<span class="sn-item"><span class="sn-key">Gateway</span><span class="sn-val ${inside ? 'ok' : 'bad'}">${inside ? 'in subnet' : 'outside subnet'}</span></span>`;
    }
    box.classList.remove('is-empty');
    box.innerHTML =
        `<span class="sn-item"><span class="sn-key">Subnet</span><span class="sn-val">${fmt(net)}/${prefix}</span></span>` +
        `<span class="sn-item"><span class="sn-key">Hosts</span><span class="sn-val">${fmt(net + 1)} &ndash; ${fmt(bcast - 1)}</span></span>` +
        `<span class="sn-item"><span class="sn-key">Broadcast</span><span class="sn-val">${fmt(bcast)}</span></span>` + gwItem;
}

function renderModeTag() {
    const tag = $('static-ip-mode');
    tag.textContent = saved.enabled ? 'Static' : 'DHCP';
    tag.classList.toggle('custom', saved.enabled);
}

function renderNote() {
    const note = $('static-ip-note');
    let cls = 'info';
    let html = 'Applies to the Wi-Fi connection for now. On Ethernet the board keeps using DHCP.';
    if (ctx.eth) {
        cls = 'warning';
        html = '<strong>The board is on Ethernet, which uses DHCP.</strong> These settings apply when it connects through Wi-Fi.';
    } else if (ctx.ap) {
        cls = 'warning';
        html = '<strong>Static IP paused for this session</strong> (double reset). Correct the values or turn the switch off, then save; otherwise the next restart uses them again.';
    }
    note.className = 'auth-alert static-ip-note ' + cls;
    $('static-ip-note-text').innerHTML = html;
}

function resetForm() {
    btn.innerHTML = BTN_IDLE;
    btn.disabled = false;
    btn.classList.remove('is-saved');
    toggle.disabled = false;
    clearErrors();
    $('static-ip-success').hidden = true;
}

function renderStaticIp() {
    renderModeTag();
    renderNote();
    resetForm();
    setToggle(saved.enabled);
    fillValues(saved);
}

function sameAsSaved(next) {
    if (next.enabled !== saved.enabled) return false;
    return !next.enabled || FIELDS.every(f => next[f] === saved[f]);
}

function showNoChanges(freeze) {
    btn.innerHTML = 'No changes';
    if (!freeze) timers.push(setTimeout(() => { btn.innerHTML = BTN_IDLE; }, NO_CHANGE_MS));
}

function startRestart(next) {
    btn.innerHTML = ICON_OK + ' Saved';
    btn.classList.add('is-saved');
    btn.disabled = true;
    toggle.disabled = true;
    FIELDS.forEach(f => { input(f).disabled = true; });
    const cd = `<span class="countdown" id="static-ip-countdown">${RESTART_S}</span>`;
    $('static-ip-success-text').innerHTML = next.enabled
        ? `Saved. The board is restarting at <code>${next.ip}</code>, this page opens <code>http://${next.ip}</code> in ${cd} s.`
        : `Saved. The board is restarting with DHCP, this page reloads in ${cd} s. If the address changes, find the board in your router as <code>${HOSTNAME}</code>.`;
    $('static-ip-success').hidden = false;
    setSidebar(true);

    let left = RESTART_S;
    const t = setInterval(() => {
        left -= 1;
        $('static-ip-countdown').textContent = Math.max(0, left);
        if (left <= 0) {                     // "reload": the board is back with the new configuration
            clearInterval(t);
            saved = next.enabled ? { ...next } : { ...saved, enabled: false };
            ctx = {};
            renderAll();
        }
    }, 1000);
    timers.push(t);
}

function submit() {
    if (btn.disabled) return;
    clearErrors();
    const next = readValues();
    if (next.enabled) {
        const err = validate(next);
        const bad = FIELDS.filter(f => err[f]);
        if (bad.length) { showFieldErrors(err); input(bad[0]).focus(); return; }
    }
    btn.innerHTML = '<div class="spinner" style="width:14px;height:14px;border-width:1px;"></div> Saving...';
    btn.disabled = true;
    timers.push(setTimeout(() => {           // simulated POST /api/network/static-ip
        btn.disabled = false;
        btn.innerHTML = BTN_IDLE;
        if (sameAsSaved(next)) { showNoChanges(false); return; }
        startRestart(next);
    }, 600));
}

FIELDS.forEach(f => input(f).addEventListener('input', () => {
    setFieldError(f, null);
    $('static-ip-error').hidden = true;
    renderSubnet();
    if (!btn.disabled) btn.innerHTML = BTN_IDLE;
}));
toggle.addEventListener('change', () => {
    setToggle(toggle.checked);
    clearErrors();
    if (!btn.disabled) btn.innerHTML = BTN_IDLE;
    if (toggle.checked && input('ip').value === '') input('ip').focus();
});
form.addEventListener('submit', (e) => { e.preventDefault(); submit(); });

// ---------- Rest of the page (v1.20.0), only what the states change ----------
function badge(el, cls, text, ind) {
    el.className = 'link-badge ' + cls + (el.id === 'w5500-badge' ? ' w5500-badge' : '');
    el.querySelector('.status-indicator').className = 'status-indicator ' + ind;
    el.querySelector('.badge-text').textContent = text;
}

function setSidebar(restarting) {
    const link = ctx.eth ? 'Ethernet' : 'Wi-Fi';
    const state = restarting ? 'Restarting...' : (ctx.ap ? 'AP mode' : 'Connected');
    $('lbl-wifi').textContent = `${link}: ${state}`;
    $('ind-wifi').className = 'status-indicator ' + (restarting || ctx.ap ? 'warning' : 'success');
    $('sidebar-session').hidden = !!ctx.ap;
}

function renderWifi() {
    const sec = '#sec-wifi ';
    const field = (k) => q(`${sec}[data-net-field="${k}"]`);
    const notice = q(sec + '[data-net-notice]');
    const statik = saved.enabled && !ctx.ap;
    field('signal').innerHTML = `<span class="signal sig-good" data-level="3" aria-hidden="true"><i></i><i></i><i></i><i></i></span>` +
        `<span>-58 dBm</span><span class="signal-word sig-good">Good</span>`;
    notice.hidden = true;
    if (ctx.eth) {
        badge(q(sec + '[data-net-badge]'), 'idle', 'Inactive', 'off');
        ['signal', 'ip', 'gateway', 'dhcp'].forEach(k => { field(k).textContent = '—'; });
        q(sec + '[data-net-notice-text]').innerHTML = '<b>Not the active link.</b> The board is connected through another link.';
        notice.hidden = false;
    } else if (ctx.ap) {
        badge(q(sec + '[data-net-badge]'), 'connecting', 'Access point', 'warning');
        field('ssid').textContent = 'ESP32-NUT-Setup';
        field('signal').textContent = '—';
        field('ip').textContent = '192.168.4.1';
        field('gateway').textContent = '—';
        field('dhcp').textContent = '—';
    } else {
        badge(q(sec + '[data-net-badge]'), 'connected', 'Connected', 'success');
        field('ssid').textContent = 'HomeNetwork';
        field('ip').textContent = statik ? saved.ip : WIFI_DHCP.ip;
        field('gateway').textContent = statik ? saved.gateway : WIFI_DHCP.gateway;
        field('dhcp').textContent = statik ? 'Off' : 'On';
    }
    $('sec-eth').hidden = !ctx.eth;
}

// W5500 section: off in every state except "Ethernet active"
function renderW5500() {
    const on = !!ctx.eth;
    $('w5500-enabled').checked = on;
    $('w5500-state').textContent = on ? 'On' : 'Off';
    $('w5500-state').classList.toggle('on', on);
    $('w5500-form').classList.toggle('is-off', !on);
    $('w5500-mode-row').hidden = !on;
    q('input[name="w5500-mode"][value="auto"]').checked = on;
    Object.keys(W5500_PINS).forEach(p => {
        const el = $('w5500-' + p);
        el.value = on ? W5500_PINS[p] : '';
        el.closest('.pin-cell').classList.toggle('is-set', on);
    });
    if (on) badge($('w5500-badge'), 'connected', 'Active', 'success');
    else badge($('w5500-badge'), 'idle', 'Off', 'off');
}

function renderAll() {
    renderWifi();
    renderW5500();
    renderStaticIp();
    setSidebar(false);
}

// ---------- State switch ----------
function applyState(state) {
    document.querySelectorAll('.mock-switcher button').forEach(b =>
        b.classList.toggle('on', b.dataset.state === state));
    $('mock-note').innerHTML = NOTES[state] || '';

    const stage = $('phone-stage');
    const app = $('app');
    if (state === 'mobile') {
        stage.hidden = false;
        app.hidden = true;
        stage.querySelectorAll('iframe').forEach(f => { if (!f.src) f.src = f.dataset.src; });
        return;
    }
    stage.hidden = true;
    app.hidden = false;
    clearTimers();

    const st = STATES[state];
    saved = { ...st.saved };
    ctx = { eth: !!st.eth, ap: !!st.ap };
    renderAll();

    if (st.typedOn) setToggle(true);
    if (st.typedOff) setToggle(false);
    if (st.typed) fillValues(st.typed);
    if (st.show === 'validate') showFieldErrors(validate(readValues()));
    if (st.show === 'api') showApiError(st.api);
    if (st.show === 'unchanged') showNoChanges(true);
    if (st.show === 'restart') startRestart(readValues());
}

document.querySelectorAll('.mock-switcher button').forEach(b =>
    b.addEventListener('click', () => applyState(b.dataset.state)));

// ?embed=1&state=...&scroll=static is used by the phone frames
const params = new URLSearchParams(location.search);
if (params.get('embed') === '1') document.body.classList.add('mock-embed');
applyState(params.get('state') || 'dhcp');
if (params.get('scroll') === 'static') {
    window.addEventListener('load', () => {
        const area = q('.content-area');
        area.scrollTop += $('sec-static-ip').getBoundingClientRect().top - area.getBoundingClientRect().top - 16;
    });
}
