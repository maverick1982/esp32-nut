import { test, expect } from '@playwright/test';
import { serveIndex } from './support/webui';

// Status indicators in the header (fetchSystemStatus in bundle.js). The states are
// the ones /api/system-status really sends (src/network/web_config_server.cpp):
// Wi-Fi = SSID, "AP Mode Active" or "Connecting"; UPS = model or "Disconnected",
// with ups.stale when the attached UPS stops answering, or "Not supported yet" with
// ups.unsupported for a recognised Q* UPS (US-132, WebApiJson::upsStatusJson).
const CASES = [
  {
    name: 'connected: SSID and UPS model are green',
    status: { wifi: { status: 'HomeNetwork' }, ups: { status: 'Eaton 3S' } },
    wifi: { label: 'Wi-Fi: HomeNetwork', level: 'success' },
    ups: { label: 'UPS: Eaton 3S', level: 'success' },
  },
  {
    name: 'access point mode is info, missing UPS is danger',
    status: { wifi: { status: 'AP Mode Active' }, ups: { status: 'Disconnected' } },
    wifi: { label: 'Wi-Fi: AP Mode Active', level: 'info' },
    ups: { label: 'UPS: Disconnected', level: 'danger' },
  },
  {
    name: 'Wi-Fi connecting and stale UPS data are warnings',
    status: { wifi: { status: 'Connecting' }, ups: { status: 'Eaton 3S', stale: true } },
    wifi: { label: 'Wi-Fi: Connecting', level: 'warning' },
    ups: { label: 'UPS: Eaton 3S (stale)', level: 'warning' },
  },
  {
    // US-132: Q* UPS recognised but not supported yet
    name: 'recognised Q* UPS not supported yet is a warning',
    status: { wifi: { status: 'HomeNetwork' }, ups: { status: 'Not supported yet', unsupported: 'Q* UPS (USB transport: sgs)' } },
    wifi: { label: 'Wi-Fi: HomeNetwork', level: 'success' },
    ups: { label: 'UPS: Not supported yet', level: 'warning' },
  },
];

async function expectIndicator(page, id, expected) {
  await expect(page.locator(`#lbl-${id}`)).toHaveText(expected.label);
  await expect(page.locator(`#ind-${id}`)).toHaveClass(`status-indicator ${expected.level}`);
}

// PR #177: chip temperature from diagnostics.chip_temperature_celsius, sent only with a
// valid reading. Green below 70 °C, amber from 70 °C, red from 85 °C, never pulsing.
const CHIP_CASES = [
  { celsius: 42.3, label: 'Chip: 42.3 °C', level: 'success' },
  { celsius: 69.9, label: 'Chip: 69.9 °C', level: 'success' },
  { celsius: 70, label: 'Chip: 70.0 °C', level: 'warning' },
  { celsius: 84.9, label: 'Chip: 84.9 °C', level: 'warning' },
  { celsius: 85, label: 'Chip: 85.0 °C', level: 'danger' },
];

async function serveChipTemperature(page, diagnostics) {
  await serveIndex(page);
  await page.route('**/api/system-status', route => route.fulfill({
    json: { ...CASES[0].status, diagnostics },
  }));
  await page.goto('http://esp32.local/');
}

test.describe('Chip temperature', () => {
  for (const c of CHIP_CASES) {
    test(`${c.celsius} °C is a steady ${c.level} indicator`, async ({ page }) => {
      await serveChipTemperature(page, { chip_temperature_celsius: c.celsius });
      await expect(page.locator('#lbl-chip-temp')).toHaveText(c.label);
      const dot = page.locator('#ind-chip-temp');
      await expect(dot).toHaveClass(`status-indicator ${c.level} steady`);
      await expect(dot).toHaveCSS('animation-name', 'none');
    });
  }

  test('hidden without a valid reading', async ({ page }) => {
    await serveChipTemperature(page, { heap_free: 140000 });
    await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: HomeNetwork');
    await expect(page.locator('#chip-temp-item')).toHaveCount(1);
    await expect(page.locator('#chip-temp-item')).toBeHidden();
  });

  test('shown in degrees Celsius, with no unit setting', async ({ page }) => {
    await serveChipTemperature(page, { chip_temperature_celsius: 42.3 });
    await expect(page.locator('#chip-temp-item')).toBeVisible();
    await page.locator('[data-target="board"]').click();
    await expect(page.locator('#temperature-unit')).toHaveCount(0);
  });
});

test.describe('Status indicators', () => {
  for (const c of CASES) {
    test(c.name, async ({ page }) => {
      await serveIndex(page);
      await page.route('**/api/system-status', route => route.fulfill({ json: c.status }));
      await page.goto('http://esp32.local/');

      await expectIndicator(page, 'wifi', c.wifi);
      await expectIndicator(page, 'ups', c.ups);
    });
  }

  test('device not answering shows both indicators offline', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.abort('connectionrefused'));
    await page.goto('http://esp32.local/');

    await expectIndicator(page, 'wifi', { label: 'Wi-Fi: Offline', level: 'danger' });
    await expectIndicator(page, 'ups', { label: 'UPS: Offline', level: 'danger' });
  });

  // US-065: the UPS tab is active on load, so /api/ups-vars starts first. The status
  // poll must not wait for it. The clock is installed and never advanced, so no
  // setInterval runs: the indicators can only come from the poll made on load, while
  // /api/ups-vars is still pending (with a shared in-flight flag they never appear).
  test('indicators come from the first poll while /api/ups-vars is still pending', async ({ page }) => {
    await page.clock.install();
    await serveIndex(page);
    let releaseUpsVars;
    const upsVarsHeld = new Promise(resolve => { releaseUpsVars = resolve; });
    let upsVarsRequested = false;
    await page.route('**/api/ups-vars', async route => {
      upsVarsRequested = true;
      await upsVarsHeld;
      await route.fulfill({ json: {} }).catch(() => {});
    });
    await page.route('**/api/system-status', route =>
      route.fulfill({ json: CASES[0].status }));
    await page.goto('http://esp32.local/');

    await expectIndicator(page, 'wifi', CASES[0].wifi);
    await expectIndicator(page, 'ups', CASES[0].ups);
    expect(upsVarsRequested).toBe(true);
    releaseUpsVars();
  });

  test('the status poll sends one request at a time', async ({ page }) => {
    await page.clock.install();
    await serveIndex(page);
    let requests = 0;
    let releaseStatus;
    const statusHeld = new Promise(resolve => { releaseStatus = resolve; });
    await page.route('**/api/system-status', async route => {
      requests++;
      if (requests === 1) await statusHeld;
      await route.fulfill({ json: CASES[0].status }).catch(() => {});
    });
    await page.goto('http://esp32.local/');
    await expect.poll(() => requests).toBe(1);

    // Two intervals pass while the first answer is pending: no second request
    await page.clock.runFor(7000);
    expect(requests).toBe(1);

    releaseStatus();
    await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: HomeNetwork');
    await page.clock.runFor(3000);
    await expect.poll(() => requests).toBe(2);
  });
});

// US-142 (#129): time since boot in the sidebar, from uptime_s of /api/system-status,
// with the last reset and restart in the title of the row
test.describe('Uptime (US-142)', () => {
  const FORMATS = [
    { uptime_s: 45, label: 'Uptime: 45s' },
    { uptime_s: 720, label: 'Uptime: 12m' },
    { uptime_s: 11520, label: 'Uptime: 3h 12m' },
    { uptime_s: 442800, label: 'Uptime: 5d 3h' },
  ];

  for (const f of FORMATS) {
    test(`${f.uptime_s} s is shown as "${f.label}"`, async ({ page }) => {
      await serveIndex(page);
      await page.route('**/api/system-status', route =>
        route.fulfill({ json: { ...CASES[0].status, uptime_s: f.uptime_s } }));
      await page.goto('http://esp32.local/');

      await expect(page.locator('#lbl-uptime')).toHaveText(f.label);
    });
  }

  test('answer without uptime_s shows "--"', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.fulfill({ json: CASES[0].status }));
    await page.goto('http://esp32.local/');

    await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: HomeNetwork');
    await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: --');
    await expect(page.locator('#status-uptime')).not.toHaveAttribute('title');
  });

  test('board not answering shows "--"', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.abort('connectionrefused'));
    await page.goto('http://esp32.local/');

    await expect(page.locator('#lbl-ups')).toHaveText('UPS: Offline');
    await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: --');
  });

  test('the row stays in the sidebar on every page', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route =>
      route.fulfill({ json: { ...CASES[0].status, uptime_s: 720 } }));
    await page.goto('http://esp32.local/');
    await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: 12m');

    for (const target of ['board', 'nut', 'logs']) {
      await page.locator(`button.tab[data-target="${target}"]`).click();
      await expect(page.locator('#lbl-uptime')).toBeVisible();
      await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: 12m');
    }
  });

  test('the title carries the last reset and the last restart', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.fulfill({
      json: {
        ...CASES[0].status,
        uptime_s: 12,
        diagnostics: {
          reset_reason: 'SOFTWARE',
          coredump_partition: true,
          last_restart_cause: 'Manual restart from the Web UI',
          last_restart_manual: true,
          consecutive_restarts: 0,
        },
      },
    }));
    await page.goto('http://esp32.local/');

    await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: 12s');
    await expect(page.locator('#status-uptime')).toHaveAttribute('title',
      'Last reset: SOFTWARE\nLast restart: Manual restart from the Web UI');
  });

  test('power-on reset: the title has only the reset', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.fulfill({
      json: { ...CASES[0].status, uptime_s: 90, diagnostics: { reset_reason: 'POWERON', coredump_partition: true } },
    }));
    await page.goto('http://esp32.local/');

    await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: 1m');
    await expect(page.locator('#status-uptime')).toHaveAttribute('title', 'Last reset: POWERON');
  });
});

// Board clock in the sidebar, from "time" of /api/system-status (WebApiJson::clockStatusJson):
// green with the network time and a zone other than UTC, amber when the time is missing or the
// zone is still UTC (what a full erase leaves), "--" when the firmware sends no "time"
test.describe('Board time', () => {
  const withTime = (time) => ({ ...CASES[0].status, uptime_s: 720, ...(time ? { time } : {}) });

  async function open(page, time) {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.fulfill({ json: withTime(time) }));
    await page.goto('http://esp32.local/');
    await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: HomeNetwork');
  }

  test('network time and a zone other than UTC: green, local time and abbreviation', async ({ page }) => {
    await open(page, { synced: true, zone: 'Asia/Jakarta', local: '14:05', abbr: 'WIB' });
    await expect(page.locator('#lbl-time')).toHaveText('Time: 14:05 WIB');
    await expect(page.locator('#ind-time')).toHaveClass('status-indicator success');
    await expect(page.locator('#status-time')).toHaveAttribute('title', /Asia\/Jakarta/);
  });

  test('network time with the zone still on UTC: amber, the title says what to do', async ({ page }) => {
    await open(page, { synced: true, zone: 'UTC', local: '07:05', abbr: 'UTC' });
    await expect(page.locator('#lbl-time')).toHaveText('Time: 07:05 UTC');
    await expect(page.locator('#ind-time')).toHaveClass('status-indicator warning');
    await expect(page.locator('#status-time')).toHaveAttribute('title', /time zone is UTC/);
  });

  test('no network time: "not synced", amber', async ({ page }) => {
    await open(page, { synced: false, zone: 'Asia/Jakarta' });
    await expect(page.locator('#lbl-time')).toHaveText('Time: not synced');
    await expect(page.locator('#ind-time')).toHaveClass('status-indicator warning');
  });

  test('answer without "time" (older firmware) shows "--" and no title', async ({ page }) => {
    await open(page, null);
    await expect(page.locator('#lbl-time')).toHaveText('Time: --');
    await expect(page.locator('#ind-time')).toHaveClass('status-indicator off');
    await expect(page.locator('#status-time')).not.toHaveAttribute('title');
  });

  test('board not answering shows "--"', async ({ page }) => {
    await serveIndex(page);
    await page.route('**/api/system-status', route => route.abort('connectionrefused'));
    await page.goto('http://esp32.local/');
    await expect(page.locator('#lbl-ups')).toHaveText('UPS: Offline');
    await expect(page.locator('#lbl-time')).toHaveText('Time: --');
  });

  test('a click and the Enter key open the Time settings on the Board Settings tab', async ({ page }) => {
    await open(page, { synced: true, zone: 'UTC', local: '07:05', abbr: 'UTC' });

    await page.locator('#status-time').click();
    await expect(page.locator('.tab.active')).toHaveAttribute('data-target', 'board');
    await expect(page.locator('#time-section')).toBeVisible();

    await page.locator('button.tab[data-target="nut"]').click();
    await expect(page.locator('.tab.active')).toHaveAttribute('data-target', 'nut');
    await page.locator('#status-time').focus();
    await page.keyboard.press('Enter');
    await expect(page.locator('.tab.active')).toHaveAttribute('data-target', 'board');
  });

  // The Time section is below the fold at 1280x600. The page scrolls in .content-area: moving it
  // back to the top by script fires no user event, so only the next timed scroll brings the
  // section back
  async function clickAndScrollBack(page) {
    await page.setViewportSize({ width: 1280, height: 600 });
    await page.clock.install();
    await open(page, { synced: true, zone: 'UTC', local: '07:05', abbr: 'UTC' });
    await page.locator('#status-time').click();
    await page.clock.runFor(200);
    await expect(page.locator('#time-section')).toBeInViewport();
  }
  const scrollToTop = (page) => page.locator('.content-area').evaluate(el => { el.scrollTop = 0; });

  test('the scroll to the Time settings is repeated while the page fills in', async ({ page }) => {
    await clickAndScrollBack(page);
    await scrollToTop(page);
    await expect(page.locator('#time-section')).not.toBeInViewport();
    await page.clock.runFor(1000);
    await expect(page.locator('#time-section')).toBeInViewport();
  });

  test('a key pressed after the click stops the scroll, also with the focus on the Time row', async ({ page }) => {
    await clickAndScrollBack(page);
    await expect(page.locator('#status-time')).toBeFocused();
    await page.keyboard.press('PageUp');
    await scrollToTop(page);
    await page.clock.runFor(3000);
    await expect(page.locator('#time-section')).not.toBeInViewport();
  });

  test('a mouse button after the click stops the scroll', async ({ page }) => {
    await clickAndScrollBack(page);
    await page.locator('.content-area').dispatchEvent('pointerdown');
    await scrollToTop(page);
    await page.clock.runFor(3000);
    await expect(page.locator('#time-section')).not.toBeInViewport();
  });

  test('the row stays in the sidebar on every page', async ({ page }) => {
    await open(page, { synced: true, zone: 'Asia/Jakarta', local: '14:05', abbr: 'WIB' });
    for (const target of ['board', 'nut', 'logs']) {
      await page.locator(`button.tab[data-target="${target}"]`).click();
      await expect(page.locator('#lbl-time')).toBeVisible();
      await expect(page.locator('#lbl-time')).toHaveText('Time: 14:05 WIB');
    }
  });
});
