import { test, expect, Page } from '@playwright/test';
import { clickTab, serveIndex } from './support/webui';

// US-094 — "Board" page: status LED (on/off + 5 brightness levels, applied
// immediately) and the UPS USB port (boards with 2+ host ports, saved with a
// restart). Serves the real data/www sources (support/webui.ts) and mocks
// GET/POST /api/board with page.route.

interface GpioRange { first: number; last: number; reason: string }

interface LedPinJson {
  gpio: number;
  default: number;
  gpio_max: number;
  reserved: GpioRange[];
  caution: GpioRange[];
  strapping: number[];
  conflict?: number;
}

interface BoardJson {
  id: string;
  label: string;
  led?: { present: boolean; on: boolean; level: number; levels: number };
  // US-180
  led_pin?: LedPinJson;
  usb: { ports: { id: string; label: string }[]; port: string };
  // US-114
  auto_shutdown?: { on: boolean; available: boolean; reason?: string };
}

interface Mock {
  board: BoardJson;
  postStatus: number;
  postError: string;
  posts: { contentType: string | undefined; body: Record<string, unknown> }[];
  getHits: number;
}

function s3Board(): BoardJson {
  return {
    id: 'esp32s3_devkit',
    label: 'ESP32-S3 DevKitC-1',
    led: { present: true, on: true, level: 3, levels: 5 },
    usb: { ports: [{ id: 'otg', label: 'USB OTG' }], port: 'otg' },
    auto_shutdown: { on: false, available: true },
  };
}

// GET /api/board of the ESP32-S3 image (WebApiJson::boardSettingsJson)
function s3LedPin(gpio = 48): LedPinJson {
  return {
    gpio, default: 48, gpio_max: 48,
    reserved: [
      { first: 19, last: 20, reason: 'USB port of the UPS' },
      { first: 22, last: 25, reason: 'not present on the ESP32-S3' },
      { first: 26, last: 32, reason: 'flash and PSRAM' },
      { first: 43, last: 44, reason: 'serial console' },
    ],
    caution: [{ first: 33, last: 37, reason: 'octal PSRAM' }],
    strapping: [0, 3, 45, 46],
  };
}

function dualBoard(withLed: boolean): BoardJson {
  const b: BoardJson = {
    id: 'esp32p4_dual_usb_test',
    label: 'ESP32-P4 dual USB (test profile)',
    usb: { ports: [{ id: 'hs', label: 'High-Speed' }, { id: 'fs', label: 'Full-Speed' }], port: 'hs' },
    auto_shutdown: { on: false, available: true },
  };
  if (withLed) b.led = { present: true, on: true, level: 3, levels: 5 };
  return b;
}

let mock: Mock;

async function openBoardTab(page: Page) {
  await page.goto('http://esp32.local/');
  await clickTab(page, 'board');
  await expect(page.locator('#content-board')).toHaveClass(/active/);
  await expect(page.locator('#board-name')).toHaveText(mock.board.label);
}

function levelButton(page: Page, n: number) {
  return page.locator(`#level-picker button[data-level="${n}"]`);
}

test.describe('Board page (US-094)', () => {
  test.beforeEach(async ({ page }) => {
    mock = { board: s3Board(), postStatus: 200, postError: '', posts: [], getHits: 0 };

    // Page, assets and API catch-all first: the mocks below take precedence
    await serveIndex(page);

    await page.route('**/api/config', route => route.fulfill({ json: {} }));
    await page.route('**/api/system-status', route => route.fulfill({
      json: { wifi: { status: 'Connected', ssid: 'lab', ip: '192.168.1.50' }, ups: { status: 'Connected' } },
    }));
    await page.route('**/api/ups-vars', route => route.fulfill({
      json: { 'ups.status': 'OL', 'battery.charge': '100' },
    }));
    await page.route('**/api/auth/status', route => route.fulfill({
      json: { configured: true, authenticated: true, ap_mode: false, username: 'admin' },
    }));
    await page.route('**/api/board', route => {
      const req = route.request();
      if (req.method() === 'GET') {
        mock.getHits++;
        return route.fulfill({ json: mock.board });
      }
      const body = req.postDataJSON() as Record<string, unknown>;
      mock.posts.push({ contentType: req.headers()['content-type'], body });
      if (mock.postStatus !== 200) {
        return route.fulfill({ status: mock.postStatus, json: { error: mock.postError } });
      }
      let restart = false;
      if (typeof body.led_on === 'boolean' && mock.board.led) mock.board.led.on = body.led_on;
      if (typeof body.led_level === 'number' && mock.board.led) mock.board.led.level = body.led_level;
      if (typeof body.led_pin === 'number' && mock.board.led_pin) {
        mock.board.led_pin.gpio = body.led_pin;
        // The W5500 no longer holds the pin: the LED is back
        delete mock.board.led_pin.conflict;
        mock.board.led = mock.board.led || { present: true, on: true, level: 3, levels: 5 };
      }
      if (typeof body.auto_shutdown === 'boolean' && mock.board.auto_shutdown) {
        mock.board.auto_shutdown.on = body.auto_shutdown;
      }
      if (typeof body.usb_port === 'string' && body.usb_port !== mock.board.usb.port) {
        mock.board.usb.port = body.usb_port;
        restart = true;
      }
      return route.fulfill({ json: { success: true, restart } });
    });
  });

  test('menu entry between MQTT and Web Login, one GET per opening', async ({ page }) => {
    await page.goto('http://esp32.local/');
    const tab = page.locator('button.tab[data-target="board"]');
    await expect(tab).toHaveText('Board Settings');
    const targets = await page.locator('nav.tabs button.tab').evaluateAll(
      els => els.map(e => e.getAttribute('data-target')));
    // US-168: the MQTT tab comes right after NUT Server
    expect(targets.indexOf('board')).toBe(targets.indexOf('mqtt') + 1);
    expect(targets.indexOf('weblogin')).toBe(targets.indexOf('board') + 1);
    expect(mock.getHits).toBe(0);

    await tab.click();
    await expect(page.locator('.page-title')).toHaveText('Board Settings');
    await expect(page.locator('#board-name')).toHaveText('ESP32-S3 DevKitC-1');
    await expect(page.locator('#board-profile')).toHaveAttribute('title', /esp32s3_devkit/);
    expect(mock.getHits).toBe(1);
  });

  test('S3: LED on at level 3, no USB section; level 5 and LED off are applied immediately', async ({ page }) => {
    await openBoardTab(page);

    await expect(page.locator('#led-section')).toBeVisible();
    await expect(page.locator('#usb-section')).toBeHidden();
    await expect(page.locator('#led-on')).toBeChecked();
    await expect(page.locator('#level-picker button[data-level]')).toHaveCount(5);
    await expect(levelButton(page, 3)).toHaveAttribute('aria-checked', 'true');
    await expect(page.locator('#level-readout')).toHaveText('Level 3');
    // No Save button for the LED
    await expect(page.locator('#led-section button[type="submit"]')).toHaveCount(0);

    await levelButton(page, 5).click();
    await expect(page.locator('#led-result')).toContainText('Applied');
    await expect(page.locator('#led-result')).toContainText('level 3 →');
    await expect(page.locator('#led-result')).toContainText('5');
    expect(mock.posts).toHaveLength(1);
    expect(mock.posts[0].contentType).toContain('application/json');
    expect(mock.posts[0].body).toEqual({ led_level: 5 });
    await expect(levelButton(page, 5)).toHaveAttribute('aria-checked', 'true');
    await expect(levelButton(page, 3)).toHaveAttribute('aria-checked', 'false');
    await expect(page.locator('#level-readout')).toHaveText('Level 5');
    // Only the level number, never the 0-255 value
    await expect(page.locator('#led-section')).not.toContainText('255');

    // The result fades after ~4 s
    await expect(page.locator('#led-result')).toBeEmpty({ timeout: 8000 });

    await page.locator('#led-section label.switch').click();
    await expect(page.locator('#led-result')).toContainText('LED off');
    expect(mock.posts).toHaveLength(2);
    expect(mock.posts[1].body).toEqual({ led_on: false });
    await expect(page.locator('#led-on')).not.toBeChecked();
    for (let n = 1; n <= 5; n++) await expect(levelButton(page, n)).toBeDisabled();
    await expect(page.locator('#row-brightness')).toHaveClass(/is-disabled/);
    await expect(page.locator('#level-readout')).toHaveText('LED off · level 5 kept');
  });

  test('two USB ports: choose Full-Speed, Save & restart posts the port and shows the restart', async ({ page }) => {
    mock.board = dualBoard(true);
    await openBoardTab(page);

    const usb = page.locator('#usb-section');
    await expect(usb).toBeVisible();
    await expect(usb).toContainText('Changing the port restarts the board');
    await expect(page.locator('#usb-port input[name="usb-port"]')).toHaveCount(2);
    await expect(page.locator('#usb-port input[value="hs"]')).toBeChecked();
    await expect(page.locator('#btn-save-usb')).toBeDisabled();

    await page.locator('#usb-port .port-card', { hasText: 'Full-Speed' }).click();
    await expect(page.locator('#usb-port input[value="fs"]')).toBeChecked();
    await expect(page.locator('#btn-save-usb')).toBeEnabled();

    // Back to the saved port: nothing to save
    await page.locator('#usb-port .port-card', { hasText: 'High-Speed' }).click();
    await expect(page.locator('#btn-save-usb')).toBeDisabled();
    await page.locator('#usb-port .port-card', { hasText: 'Full-Speed' }).click();

    await page.locator('#btn-save-usb').click();
    await expect(page.locator('#board-success')).toBeVisible();
    await expect(page.locator('#board-success')).toContainText('The board is restarting');
    expect(mock.posts).toHaveLength(1);
    expect(mock.posts[0].body).toEqual({ usb_port: 'fs' });
    await expect(page.locator('#btn-save-usb')).toBeDisabled();
    await expect(page.locator('#btn-save-usb')).toContainText('Restarting');
  });

  test('board without status LED: no LED section, USB section only', async ({ page }) => {
    mock.board = dualBoard(false);
    await openBoardTab(page);

    await expect(page.locator('#usb-section')).toBeVisible();
    await expect(page.locator('#led-section')).not.toBeVisible();
  });

  test('POST rejected with 400: error shown, control back to the previous value', async ({ page }) => {
    await openBoardTab(page);
    mock.postStatus = 400;
    mock.postError = 'Invalid LED level';

    await levelButton(page, 4).click();
    await expect(page.locator('#led-error')).toBeVisible();
    await expect(page.locator('#led-error')).toContainText('Invalid LED level');
    await expect(page.locator('#level-picker')).toHaveClass(/invalid/);
    expect(mock.posts[0].body).toEqual({ led_level: 4 });
    await expect(levelButton(page, 3)).toHaveAttribute('aria-checked', 'true');
    await expect(levelButton(page, 4)).toHaveAttribute('aria-checked', 'false');
    await expect(page.locator('#level-readout')).toHaveText('Level 3');
    await expect(page.locator('#led-result')).toBeEmpty();

    // The switch goes back to "on" as well
    await page.locator('#led-section label.switch').click();
    await expect.poll(() => mock.posts.length).toBe(2);
    await expect(page.locator('#led-error')).toContainText('Invalid LED level');
    expect(mock.posts[1].body).toEqual({ led_on: false });
    await expect(page.locator('#led-on')).toBeChecked();
    await expect(levelButton(page, 2)).toBeEnabled();
  });

  // US-180 (#225): GPIO of the status LED
  test('LED pin: GPIO 35 shows the PSRAM warning and is applied without a restart', async ({ page }) => {
    mock.board.led_pin = s3LedPin();
    await openBoardTab(page);

    await expect(page.locator('#row-led-pin')).toBeVisible();
    await expect(page.locator('#led-pin')).toHaveValue('48');
    await expect(page.locator('#led-pin-apply')).toBeDisabled();
    await expect(page.locator('#led-pin-default')).toBeHidden();
    await expect(page.locator('#led-pin-note')).toBeHidden();
    await expect(page.locator('#row-led-pin a')).toHaveAttribute(
      'href', 'https://github.com/maverick1982/esp32-nut#known-led-pins');

    await page.locator('#led-pin').fill('35');
    await expect(page.locator('#led-pin-note')).toContainText('octal PSRAM');
    await expect(page.locator('#led-pin-note')).toHaveClass(/warning/);
    await page.locator('#led-pin-apply').click();

    await expect(page.locator('#led-result')).toContainText('LED moved to GPIO 35');
    expect(mock.posts.map(p => p.body)).toEqual([{ led_pin: 35 }]);
    await expect(page.locator('#led-pin-apply')).toBeDisabled();
    await expect(page.locator('#led-pin-default')).toHaveText('Use default (48)');
    await expect(page.locator('#usb-section')).toBeHidden();

    await page.locator('#led-pin-default').click();
    await expect(page.locator('#led-result')).toContainText('LED moved to GPIO 48');
    expect(mock.posts[1].body).toEqual({ led_pin: 48 });
    await expect(page.locator('#led-pin')).toHaveValue('48');
    await expect(page.locator('#led-pin-default')).toBeHidden();
    await expect(page.locator('#led-pin-note')).toBeHidden();
  });

  test('LED pin: reserved, missing and invalid GPIOs cannot be applied', async ({ page }) => {
    mock.board.led_pin = s3LedPin();
    await openBoardTab(page);

    const refused: [string, string][] = [
      ['27', 'GPIO 27 cannot be used for the status LED: flash and PSRAM'],
      ['19', 'GPIO 19 cannot be used for the status LED: USB port of the UPS'],
      ['49', 'GPIO 49 does not exist on this board'],
      ['-1', 'GPIO -1 does not exist on this board'],
      ['3.5', 'Enter a whole number'],
    ];
    for (const [value, text] of refused) {
      await page.locator('#led-pin').fill(value);
      await expect(page.locator('#led-pin-note')).toContainText(text);
      await expect(page.locator('#led-pin-note')).not.toHaveClass(/warning/);
      await expect(page.locator('#led-pin-apply')).toBeDisabled();
      await page.locator('#led-pin').press('Enter');
    }
    await page.locator('#led-pin').fill('');
    await expect(page.locator('#led-pin-apply')).toBeDisabled();
    await page.locator('#led-pin').press('Enter');
    expect(mock.posts).toHaveLength(0);

    await page.locator('#led-pin').fill('45');
    await expect(page.locator('#led-pin-note')).toContainText('GPIO 45 is a strapping pin');
    await expect(page.locator('#led-pin-apply')).toBeEnabled();
  });

  test('LED pin: refused by the board, the message is shown and the saved pin stays', async ({ page }) => {
    mock.board.led_pin = s3LedPin();
    await openBoardTab(page);
    mock.postStatus = 400;
    mock.postError = 'GPIO 21 is used by the W5500';

    await page.locator('#led-pin').fill('21');
    await page.locator('#led-pin').press('Enter');
    await expect(page.locator('#led-pin-note')).toContainText('GPIO 21 is used by the W5500');
    await expect(page.locator('#led-pin')).toHaveValue('21');
    await expect(page.locator('#led-result')).toBeEmpty();
    expect(mock.posts).toHaveLength(1);
    // Still on 48: the default is in use
    await expect(page.locator('#led-pin-default')).toBeHidden();
    await expect(page.locator('#level-picker')).not.toHaveClass(/invalid/);
  });

  test('LED pin taken by the W5500: only the pin row, and a free pin brings the LED back', async ({ page }) => {
    mock.board.led_pin = { ...s3LedPin(), conflict: 48 };
    delete mock.board.led;
    await openBoardTab(page);

    await expect(page.locator('#led-section')).toBeVisible();
    await expect(page.locator('#row-led-pin')).toBeVisible();
    await expect(page.locator('#row-led-on')).toBeHidden();
    await expect(page.locator('#row-brightness')).toBeHidden();
    await expect(page.locator('#led-pin-note')).toContainText('GPIO 48 is used by the W5500');

    await page.locator('#led-pin').fill('21');
    await page.locator('#led-pin-apply').click();
    await expect(page.locator('#row-led-on')).toBeVisible();
    await expect(page.locator('#row-brightness')).toBeVisible();
    await expect(page.locator('#led-pin-note')).toBeHidden();
    await expect(page.locator('#led-result')).toContainText('LED moved to GPIO 21');
  });

  test('LED pin: no row on a board without the setting', async ({ page }) => {
    await openBoardTab(page);
    await expect(page.locator('#led-section')).toBeVisible();
    await expect(page.locator('#row-led-pin')).toBeHidden();
  });

  test('375 px: no horizontal scroll with LED and two USB ports', async ({ page }) => {
    await page.setViewportSize({ width: 375, height: 812 });
    mock.board = dualBoard(true);
    mock.board.led_pin = s3LedPin(35);
    await openBoardTab(page);
    await expect(page.locator('#usb-section')).toBeVisible();
    await expect(page.locator('#row-led-pin')).toBeVisible();

    const overflow = await page.evaluate(() => {
      const doc = document.documentElement;
      const area = document.querySelector('.content-area')!;
      return { page: doc.scrollWidth - doc.clientWidth, area: area.scrollWidth - area.clientWidth };
    });
    expect(overflow.page, 'page horizontal overflow').toBeLessThanOrEqual(0);
    expect(overflow.area, '.content-area horizontal overflow').toBeLessThanOrEqual(0);

    // The text of the LED pin row is above the field, not squeezed beside it
    const label = (await page.locator('#row-led-pin .board-label').boundingBox())!;
    const field = (await page.locator('#row-led-pin .led-pin-control').boundingBox())!;
    expect(label.width).toBeGreaterThan(200);
    expect(field.y).toBeGreaterThanOrEqual(label.y + label.height);

    const box = (await page.locator('#btn-save-usb').boundingBox())!;
    expect(box.x + box.width).toBeLessThanOrEqual(375);
  });

  // US-114: automatic shutdown on low battery, applied immediately like the LED
  test.describe('Automatic shutdown (US-114)', () => {
    const autosdSwitch = (page: Page) => page.locator('#autosd-section label.switch');

    test('off by default: switch enabled, explanation with the threshold', async ({ page }) => {
      await openBoardTab(page);
      const section = page.locator('#autosd-section');
      await expect(section).toBeVisible();
      await expect(section.locator('.cred-section')).toHaveText('Automatic shutdown');
      await expect(page.locator('#autosd-on')).not.toBeChecked();
      await expect(page.locator('#autosd-on')).toBeEnabled();
      await expect(page.locator('#autosd-state')).toHaveText('Off');
      await expect(page.locator('#autosd-unavailable')).toBeHidden();
      await expect(section).toContainText('OB LB');
      await expect(section).toContainText('shutdown.default');
      await expect(section).toContainText('battery.charge.low / battery.runtime.low');
      await expect(section).toContainText('depends on the model');
      // No Save button: applied immediately
      await expect(section.locator('button[type="submit"]')).toHaveCount(0);
    });

    test('turned on then off: one POST each, outcome shown', async ({ page }) => {
      await openBoardTab(page);

      await autosdSwitch(page).click();
      await expect(page.locator('#autosd-result')).toContainText('Automatic shutdown on');
      expect(mock.posts).toHaveLength(1);
      expect(mock.posts[0].contentType).toContain('application/json');
      expect(mock.posts[0].body).toEqual({ auto_shutdown: true });
      await expect(page.locator('#autosd-on')).toBeChecked();
      await expect(page.locator('#autosd-state')).toHaveText('On');

      await autosdSwitch(page).click();
      await expect(page.locator('#autosd-result')).toContainText('Automatic shutdown off');
      expect(mock.posts).toHaveLength(2);
      expect(mock.posts[1].body).toEqual({ auto_shutdown: false });
      await expect(page.locator('#autosd-on')).not.toBeChecked();
      await expect(page.locator('#autosd-state')).toHaveText('Off');

      // The saved value is what the next opening shows
      mock.board.auto_shutdown!.on = true;
      await page.locator('button.tab[data-target="ups"]').click();
      await openBoardTab(page);
      await expect(page.locator('#autosd-on')).toBeChecked();
    });

    test('the "UPS Settings tab" link opens UPS Settings', async ({ page }) => {
      await openBoardTab(page);
      await page.locator('#autosd-section [data-goto="settings"]').click();
      await expect(page.locator('#content-settings')).toHaveClass(/active/);
      await expect(page.locator('#content-board')).not.toHaveClass(/active/);
    });

    test('UPS without shutdown command: switch disabled, the page says why', async ({ page }) => {
      mock.board.auto_shutdown = { on: false, available: false, reason: 'no_command' };
      await openBoardTab(page);
      await expect(page.locator('#autosd-on')).toBeDisabled();
      await expect(page.locator('#row-autosd')).toHaveClass(/is-disabled/);
      await expect(page.locator('#autosd-unavailable')).toBeVisible();
      await expect(page.locator('#autosd-unavailable')).toContainText('this UPS offers no shutdown command');
      expect(mock.posts).toHaveLength(0);
    });

    test('no UPS connected: switch disabled, the page says why', async ({ page }) => {
      mock.board.auto_shutdown = { on: false, available: false, reason: 'no_ups' };
      await openBoardTab(page);
      await expect(page.locator('#autosd-on')).toBeDisabled();
      await expect(page.locator('#autosd-unavailable')).toContainText('no UPS connected');
    });

    test('on but no longer available: it can still be turned off', async ({ page }) => {
      mock.board.auto_shutdown = { on: true, available: false, reason: 'no_command' };
      await openBoardTab(page);
      await expect(page.locator('#autosd-on')).toBeChecked();
      await expect(page.locator('#autosd-on')).toBeEnabled();
      await expect(page.locator('#autosd-unavailable')).toBeVisible();

      await autosdSwitch(page).click();
      await expect(page.locator('#autosd-result')).toContainText('Automatic shutdown off');
      expect(mock.posts[0].body).toEqual({ auto_shutdown: false });
      // Off and not available: now it cannot be turned on again
      await expect(page.locator('#autosd-on')).not.toBeChecked();
      await expect(page.locator('#autosd-on')).toBeDisabled();
    });

    test('POST rejected with 400: message shown, switch back to off', async ({ page }) => {
      await openBoardTab(page);
      mock.postStatus = 400;
      mock.postError = 'The UPS offers no shutdown command';

      await autosdSwitch(page).click();
      await expect(page.locator('#autosd-error')).toBeVisible();
      await expect(page.locator('#autosd-error')).toContainText('The UPS offers no shutdown command');
      expect(mock.posts[0].body).toEqual({ auto_shutdown: true });
      await expect(page.locator('#autosd-on')).not.toBeChecked();
      await expect(page.locator('#autosd-state')).toHaveText('Off');
      await expect(page.locator('#autosd-result')).toBeEmpty();
      // The LED section is not touched by this error
      await expect(page.locator('#led-error')).toBeHidden();
    });
  });

  // US-142 (#133): restart the board from the last section, after a confirmation
  test.describe('Restart board (US-142)', () => {
    let restarts: { contentType: string | undefined; body: string | null }[];
    let restartStatus: number;
    let restartError: string;

    test.beforeEach(async ({ page }) => {
      restarts = [];
      restartStatus = 200;
      restartError = '';
      await page.route('**/api/system/restart', route => {
        const req = route.request();
        restarts.push({ contentType: req.headers()['content-type'], body: req.postData() });
        if (restartStatus !== 200) {
          return route.fulfill({ status: restartStatus, json: { error: restartError } });
        }
        return route.fulfill({ json: { success: true, restart: true } });
      });
    });

    test('confirmed: one JSON POST, countdown and UPS restarting in the sidebar', async ({ page }) => {
      // The clock never advances: no status poll overwrites the sidebar and the page
      // does not reload at the end of the countdown
      await page.clock.install();
      await openBoardTab(page);
      const section = page.locator('#restart-section');
      await expect(section).toBeVisible();
      await expect(section).toContainText('Restart board');
      await expect(section).toContainText('the UPS keeps running');

      let dialogText = '';
      page.once('dialog', d => { dialogText = d.message(); d.accept(); });
      await page.locator('#btn-restart-board').click();

      await expect(page.locator('#restart-success')).toBeVisible();
      await expect(page.locator('#restart-success')).toContainText('The board is restarting');
      await expect(page.locator('#restart-countdown')).toHaveText('15');
      expect(dialogText).toContain('Restart the board now?');
      expect(restarts).toHaveLength(1);
      expect(restarts[0].contentType).toContain('application/json');
      await expect(page.locator('#btn-restart-board')).toBeDisabled();
      await expect(page.locator('#btn-restart-board')).toContainText('Restarting');
      await expect(page.locator('#lbl-ups')).toHaveText('Restarting...');
      await expect(page.locator('#restart-error')).toBeHidden();

      // A second click does nothing while the board restarts
      await page.locator('#btn-restart-board').click({ force: true });
      expect(restarts).toHaveLength(1);
    });

    test('cancelled: no request, button still enabled', async ({ page }) => {
      await openBoardTab(page);
      page.once('dialog', d => d.dismiss());
      await page.locator('#btn-restart-board').click();

      await expect(page.locator('#btn-restart-board')).toBeEnabled();
      await expect(page.locator('#btn-restart-board')).toHaveText('Restart');
      await expect(page.locator('#restart-success')).toBeHidden();
      expect(restarts).toHaveLength(0);
    });

    test('409 during a firmware update: message shown, button enabled again', async ({ page }) => {
      restartStatus = 409;
      restartError = 'A firmware update is in progress';
      await openBoardTab(page);
      page.once('dialog', d => d.accept());
      await page.locator('#btn-restart-board').click();

      await expect(page.locator('#restart-error')).toBeVisible();
      await expect(page.locator('#restart-error')).toContainText('A firmware update is in progress');
      await expect(page.locator('#btn-restart-board')).toBeEnabled();
      await expect(page.locator('#btn-restart-board')).toHaveText('Restart');
      await expect(page.locator('#restart-success')).toBeHidden();
      expect(restarts).toHaveLength(1);
    });

    test('board settings not readable: the section still works', async ({ page }) => {
      await page.route('**/api/board', route => route.fulfill({ status: 500, json: { error: 'x' } }));
      await page.goto('http://esp32.local/');
      await page.locator('button.tab[data-target="board"]').click();
      await expect(page.locator('#board-error')).toBeVisible();

      await expect(page.locator('#restart-section')).toBeVisible();
      await expect(page.locator('#btn-restart-board')).toBeEnabled();
      page.once('dialog', d => d.accept());
      await page.locator('#btn-restart-board').click();
      await expect(page.locator('#restart-success')).toBeVisible();
      expect(restarts).toHaveLength(1);
    });

    test('375 px: no horizontal scroll with the restart section and three sidebar items', async ({ page }) => {
      await page.setViewportSize({ width: 375, height: 812 });
      await page.route('**/api/system-status', route => route.fulfill({
        json: { wifi: { status: 'HomeNetwork' }, ups: { status: 'Eaton 3S' }, uptime_s: 442800 },
      }));
      mock.board = dualBoard(true);
      await openBoardTab(page);
      await expect(page.locator('#lbl-uptime')).toHaveText('Uptime: 5d 3h');
      await page.locator('#restart-section').scrollIntoViewIfNeeded();

      const overflow = await page.evaluate(() => {
        const doc = document.documentElement;
        const area = document.querySelector('.content-area')!;
        const status = document.querySelector('.system-status')!;
        return {
          page: doc.scrollWidth - doc.clientWidth,
          area: area.scrollWidth - area.clientWidth,
          status: status.scrollWidth - status.clientWidth,
        };
      });
      expect(overflow.page, 'page horizontal overflow').toBeLessThanOrEqual(0);
      expect(overflow.area, '.content-area horizontal overflow').toBeLessThanOrEqual(0);
      expect(overflow.status, 'sidebar status horizontal overflow').toBeLessThanOrEqual(0);

      const box = (await page.locator('#btn-restart-board').boundingBox())!;
      expect(box.x + box.width).toBeLessThanOrEqual(375);
    });
  });
});
