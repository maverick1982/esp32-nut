// US-167 mockup: menu behaviour as planned for bundle.js, plus sample data.
// URL parameters (used by the frames of index.html):
//   menu=open           start with the menu open
//   scroll=menu-end     scroll the open menu to its last row
//   scroll=content      scroll the page content (the bar stays at the top)
//   status=offline      Wi-Fi connected, UPS disconnected (the bar dots follow)

const sidebar = document.querySelector('.sidebar');
const toggle = document.getElementById('menu-toggle');
const menu = document.getElementById('sidebar-menu');
const pageTitle = document.querySelector('.page-title');

// --- Menu: open, close, Esc, tap outside, tab choice ---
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

// --- Tabs (mockup: UPS Telemetry plus a placeholder for the others) ---
const tabs = document.querySelectorAll('.tab');
tabs.forEach(tab => tab.addEventListener('click', () => {
    tabs.forEach(t => t.classList.remove('active'));
    tab.classList.add('active');
    const ups = tab.dataset.target === 'ups';
    document.getElementById('content-ups').classList.toggle('active', ups);
    document.getElementById('content-other').classList.toggle('active', !ups);
    const name = tab.textContent.trim();
    pageTitle.textContent = name;
    document.getElementById('other-title').textContent = name;
    setMenuOpen(false, false);
}));

// The Time row opens Board Settings through the tab, so the menu closes with it
document.getElementById('status-time').addEventListener('click', () => {
    document.querySelector('.tab[data-target="board"]').click();
});

// --- Bar dots: copies of the sidebar indicators ---
function mirrorIndicator(sourceId, targetId) {
    const source = document.getElementById(sourceId);
    const target = document.getElementById(targetId);
    const copy = () => { target.className = source.className; };
    copy();
    new MutationObserver(copy).observe(source, { attributes: true, attributeFilter: ['class'] });
}
mirrorIndicator('ind-wifi', 'bar-ind-wifi');
mirrorIndicator('ind-ups', 'bar-ind-ups');

// --- Sample telemetry (Eaton 3S) ---
const ROWS = [
    ['battery.charge', '100', 'Battery charge (percent)'],
    ['battery.charge.low', '20', 'Remaining battery level when UPS switches to LB (percent)'],
    ['battery.runtime', '2400', 'Battery runtime (seconds)'],
    ['battery.type', 'PbAc', 'Battery chemistry'],
    ['device.mfr', 'EATON', 'Device manufacturer'],
    ['device.model', 'Eaton 3S 700', 'Device model'],
    ['device.serial', 'Blank', 'Device serial number'],
    ['input.transfer.high', '264', 'High voltage transfer point (V)'],
    ['input.transfer.low', '184', 'Low voltage transfer point (V)'],
    ['outlet.1.status', 'on', 'Outlet 1 status'],
    ['output.voltage', '230.0', 'Output voltage (V)'],
    ['ups.beeper.status', 'enabled', 'UPS beeper status'],
    ['ups.load', '23', 'Load on UPS (percent)'],
    ['ups.status', 'OL', 'UPS status'],
    ['ups.timer.shutdown', '-1', 'Time before the load on UPS is shut down (seconds)'],
];
document.getElementById('ups-table-body').innerHTML = ROWS
    .map(([p, v, d]) => `<tr><td>${p}</td><td>${v}</td><td>${d}</td></tr>`).join('');

// --- Frame states ---
const params = new URLSearchParams(location.search);
if (params.get('status') === 'offline') {
    document.getElementById('ind-ups').className = 'status-indicator danger';
    document.getElementById('lbl-ups').textContent = 'UPS: Disconnected';
}
if (params.get('menu') === 'open') setMenuOpen(true, false);
window.addEventListener('load', () => {
    if (params.get('scroll') === 'menu-end') menu.scrollTop = menu.scrollHeight;
    if (params.get('scroll') === 'content') {
        const content = document.getElementById('content-area');
        content.scrollTop = content.scrollHeight;
    }
});
