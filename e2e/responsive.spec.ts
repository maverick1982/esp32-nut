import { test, expect, Page } from '@playwright/test';
import { serveIndex } from './support/webui';

test.describe('Responsive Web UI', () => {
  // Impostiamo la viewport a una risoluzione tipica per mobile
  test.use({ viewport: { width: 375, height: 812 } });

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
  });

  test('should display mobile layout and prevent horizontal scroll', async ({ page }) => {
    await page.goto('http://esp32.local/');

    const appContainer = page.locator('.app-container');
    await expect(appContainer).toBeVisible();

    // Verifichiamo che i container principali abbiano ricevuto il layout a colonna
    const containerStyle = await appContainer.evaluate((el) => window.getComputedStyle(el).flexDirection);
    expect(containerStyle).toBe('column');

    // Verifichiamo che non ci sia scroll orizzontale (nessun elemento eccede la larghezza)
    const scrollWidth = await page.evaluate(() => document.documentElement.scrollWidth);
    const clientWidth = await page.evaluate(() => document.documentElement.clientWidth);

    expect(scrollWidth).toBeLessThanOrEqual(clientWidth);
  });
});

// US-167: below 768 px the sidebar is a 56 px bar (logo, name and version, Wi-Fi and
// UPS dots, hamburger button); the tabs, the status rows and the session row are in
// a panel that the button opens. Only .content-area scrolls, so the bar stays at the
// top. Above 768 px nothing changes (e2e/sidebar-layout.spec.ts, US-083).

type Status = { wifi: { status: string }; ups: { status: string }; time: object; uptime_s: number };

// UPS Telemetry with enough rows to make the page scroll on a phone
const TELEMETRY: Record<string, string> = {
  'ups.status': 'OL', 'battery.charge': '100', 'ups.load': '23', 'ups.realpower': '104',
  'battery.charge.low': '20', 'battery.runtime': '2400', 'battery.type': 'PbAc',
  'device.mfr': 'EATON', 'device.model': 'Eaton 3S 700', 'input.transfer.high': '264',
  'input.transfer.low': '184', 'outlet.1.status': 'on', 'output.voltage': '230.0',
  'ups.beeper.status': 'enabled', 'ups.mfr': 'EATON', 'ups.timer.shutdown': '-1',
};

function connected(): Status {
  return {
    wifi: { status: 'Connected' },
    ups: { status: 'Connected' },
    time: { synced: true, local: '2026-12-08 10:42:00', abbr: 'CET', zone: 'Europe/Rome' },
    uptime_s: 273420,
  };
}

// API mocks of a signed-in session, so the session row (Log out) is in the menu.
// The returned object is the live /api/system-status answer: a test may change it.
async function routeApp(page: Page): Promise<{ status: Status }> {
  await serveIndex(page);
  const mock = { status: connected() };
  await page.route('**/api/config', route => route.fulfill({ json: {} }));
  await page.route('**/api/system-status', route => route.fulfill({ json: mock.status }));
  await page.route('**/api/ups-vars', route => route.fulfill({ json: TELEMETRY }));
  await page.route('**/api/auth/status', route => route.fulfill({
    json: { configured: true, authenticated: true, ap_mode: false, username: 'admin' },
  }));
  return mock;
}

// Waits for the status rows and the session row: both change the height of the menu
async function openApp(page: Page) {
  await page.goto('http://esp32.local/');
  await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: Connected');
  await expect(page.locator('#lbl-ups')).toHaveText('UPS: Connected');
  await expect.poll(() => page.locator('#sidebar-session').evaluate(e => (e as HTMLElement).hidden)).toBe(false);
  await page.evaluate(() => document.fonts.ready);
}

const toggle = (page: Page) => page.getByRole('button', { name: 'Menu' });

async function expectMenuClosed(page: Page) {
  await expect(toggle(page)).toHaveAttribute('aria-expanded', 'false');
  await expect(page.locator('nav.tabs')).toBeHidden();
  await expect(page.locator('#btn-logout')).toBeHidden();
}

async function openMenu(page: Page) {
  await toggle(page).click();
  await expect(toggle(page)).toHaveAttribute('aria-expanded', 'true');
  await expect(page.locator('nav.tabs')).toBeVisible();
}

async function expectNoHorizontalScroll(page: Page, where: string) {
  const sizes = await page.evaluate(() => ({
    scroll: document.documentElement.scrollWidth,
    client: document.documentElement.clientWidth,
  }));
  expect(sizes.scroll, `${where}: horizontal scroll`).toBeLessThanOrEqual(sizes.client);
}

test.describe('Mobile menu (US-167): phone 390 x 844', () => {
  test.use({ viewport: { width: 390, height: 844 } });

  test('the bar is compact and the content starts right below it', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    const bar = (await page.locator('.sidebar').boundingBox())!;
    expect(bar.y).toBe(0);
    expect(bar.height).toBeLessThanOrEqual(64);
    const content = (await page.locator('.content-area').boundingBox())!;
    expect(content.y).toBeLessThanOrEqual(64);

    await expect(page.locator('.brand-icon img')).toBeVisible();
    await expect(page.locator('.brand-name')).toBeVisible();
    await expect(page.locator('.bar-status')).toBeVisible();
    await expect(toggle(page)).toBeVisible();
    await expectMenuClosed(page);
  });

  test('the bar stays at the top when the content scrolls', async ({ page }) => {
    await routeApp(page);
    await openApp(page);
    await expect(page.locator('#ups-table-body tr')).toHaveCount(Object.keys(TELEMETRY).length);

    const scrolled = await page.locator('.content-area').evaluate(el => {
      el.scrollTop = el.scrollHeight;
      return el.scrollTop;
    });
    expect(scrolled, 'the telemetry page scrolls').toBeGreaterThan(0);

    const bar = (await page.locator('.sidebar').boundingBox())!;
    expect(bar.y).toBe(0);
    await expect(toggle(page)).toBeInViewport();
    await openMenu(page);
  });

  test('the button opens the menu and choosing a tab closes it', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await expect(page.locator('#lbl-uptime')).toBeVisible();
    await expect(page.locator('#lbl-time')).toBeVisible();
    await expect(page.locator('#btn-logout')).toBeVisible();
    await expect(page.locator('#btn-logout-all')).toBeVisible();

    await page.locator('button.tab[data-target="nut"]').click();
    await expectMenuClosed(page);
    await expect(page.locator('#content-nut')).toHaveClass(/active/);
    await expect(page.locator('.page-title')).toHaveText('NUT Server');
    await expect(page).toHaveURL('http://esp32.local/#nut');
  });

  test('choosing a tab from the keyboard moves the focus to the page title', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await page.locator('button.tab[data-target="board"]').focus();
    await page.keyboard.press('Enter');
    await expectMenuClosed(page);
    await expect(page.locator('.page-title')).toHaveText('Board Settings');
    await expect(page.locator('.page-title')).toBeFocused();
  });

  test('Esc closes the menu and gives the focus back to the button', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await page.locator('button.tab[data-target="network"]').focus();
    await page.keyboard.press('Escape');
    await expectMenuClosed(page);
    await expect(toggle(page)).toBeFocused();
  });

  test('a second tap on the button closes the menu', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await toggle(page).click();
    await expectMenuClosed(page);
    await expect(toggle(page)).toBeFocused();
  });

  test('a tap outside the menu closes it', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    const menu = (await page.locator('#sidebar-menu').boundingBox())!;
    expect(menu.y + menu.height, 'the menu leaves room below it').toBeLessThan(800);
    await page.mouse.click(195, 820);
    await expectMenuClosed(page);
    await expect(page.locator('#content-ups')).toHaveClass(/active/);
  });

  test('the Time row closes the menu and opens Board Settings', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await page.locator('#status-time').click();
    await expectMenuClosed(page);
    await expect(page.locator('#content-board')).toHaveClass(/active/);
  });

  test('the button names the panel it controls', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await expect(toggle(page)).toHaveAttribute('aria-controls', 'sidebar-menu');
    await expect(toggle(page)).toHaveAttribute('aria-expanded', 'false');
    await expect(page.locator('#sidebar-menu')).toBeAttached();
  });

  test('the bar dots have the colour of the Wi-Fi and UPS indicators', async ({ page }) => {
    const mock = await routeApp(page);
    await openApp(page);

    await expect(page.locator('#ind-wifi')).toHaveClass('status-indicator success');
    await expect(page.locator('#bar-ind-wifi')).toHaveClass('status-indicator success');
    await expect(page.locator('#bar-ind-ups')).toHaveClass('status-indicator success');

    // Next poll (3 s): the UPS is gone, the bar dot follows the indicator
    mock.status = { ...connected(), ups: { status: 'Disconnected' } };
    await expect(page.locator('#ind-ups')).toHaveClass('status-indicator danger', { timeout: 10000 });
    await expect(page.locator('#bar-ind-ups')).toHaveClass('status-indicator danger');
    await expect(page.locator('#bar-ind-wifi')).toHaveClass('status-indicator success');
  });
});

test.describe('Mobile menu (US-167): short screens', () => {
  test('375 x 667: the whole menu fits, down to Log out of all devices', async ({ page }) => {
    await page.setViewportSize({ width: 375, height: 667 });
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    await expect(page.locator('#btn-logout-all')).toBeInViewport({ ratio: 1 });
  });

  test('360 x 480: the menu scrolls to Log out of all devices', async ({ page }) => {
    await page.setViewportSize({ width: 360, height: 480 });
    await routeApp(page);
    await openApp(page);

    await openMenu(page);
    const menu = page.locator('#sidebar-menu');
    const overflows = await menu.evaluate(el => el.scrollHeight > el.clientHeight);
    expect(overflows, 'the menu is taller than the screen').toBe(true);

    const last = page.locator('#btn-logout-all');
    await last.scrollIntoViewIfNeeded();
    await expect(last).toBeInViewport({ ratio: 1 });
    const bar = (await page.locator('.sidebar').boundingBox())!;
    expect(bar.y, 'the bar did not move').toBe(0);
  });
});

test.describe('Mobile menu (US-167): no horizontal scroll at 375 px', () => {
  test.use({ viewport: { width: 375, height: 812 } });

  test('with the menu closed and open', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await expectNoHorizontalScroll(page, 'menu closed');
    await openMenu(page);
    await expectNoHorizontalScroll(page, 'menu open');
  });
});

test.describe('Mobile menu (US-167): desktop', () => {
  test.use({ viewport: { width: 1280, height: 720 } });

  test('1280 px: no hamburger and no bar dots, the sidebar shows the tabs', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    await expect(page.locator('#menu-toggle')).toBeHidden();
    await expect(page.locator('.bar-status')).toBeHidden();
    await expect(page.locator('nav.tabs')).toBeVisible();
    await expect(page.locator('#btn-logout')).toBeVisible();
  });

  test('1280 px: a tab chosen from the keyboard keeps the focus', async ({ page }) => {
    await routeApp(page);
    await openApp(page);

    const tab = page.locator('button.tab[data-target="nut"]');
    await tab.focus();
    await page.keyboard.press('Enter');
    await expect(page.locator('#content-nut')).toHaveClass(/active/);
    await expect(tab).toBeFocused();
  });
});
