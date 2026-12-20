import { test, expect, Page } from '@playwright/test';
import { clickTab, serveIndex } from './support/webui';

// LED customization section of the Board page (#178): it looks and reads like the other
// sections, also at 375 px (US-167). Serves the real data/www sources and mocks GET /api/board
// and GET /api/led.

const KEYS = ['online_full', 'online_charging', 'on_battery', 'on_battery_medium', 'low_battery',
  'alarm', 'data_stale', 'error', 'connecting'];
const PATTERNS = ['solid', 'blink_slow', 'blink_fast', 'pulse_slow', 'pulse_fast', 'heartbeat', 'off',
  'alternate_slow', 'alternate_fast'];

function ledJson() {
  return {
    // every pattern on some state, so each label is rendered at least once
    states: KEYS.map((key, i) => ({ key, color: '#ff8000', color2: '#00ff00', pattern: PATTERNS[i % PATTERNS.length] })),
    patterns: PATTERNS,
    low_pct: 20, medium_pct: 50, full_pct: 95, boot_test: true,
    night: { on: true, start: 22, end: 7, level: 1 },
    time_ok: true, clock: '21:14', zone: 'Europe/Rome', night_active: false,
  };
}

async function openLedSection(page: Page) {
  await serveIndex(page);
  await page.route('**/api/board', route => route.fulfill({
    json: {
      id: 'esp32s3_devkit', label: 'ESP32-S3 DevKitC-1',
      led: { present: true, on: true, level: 3, levels: 5 },
      usb: { ports: [{ id: 'otg', label: 'USB OTG' }], port: 'otg' },
      auto_shutdown: { on: false, available: true },
    },
  }));
  await page.route('**/api/led', route => route.fulfill({ json: ledJson() }));
  await page.goto('http://esp32.local/');
  await clickTab(page, 'board');
  await expect(page.locator('#ledx-list .ledx-row[data-key]')).toHaveCount(KEYS.length);
}

test.describe('LED customization (#178)', () => {
  test('hidden without a LED (W5500 on its pin, US-171), from the one read of /api/board', async ({ page }) => {
    await serveIndex(page);
    let boardGets = 0;
    let ledGets = 0;
    await page.route('**/api/board', route => {
      boardGets++;
      return route.fulfill({
        json: {
          id: 'esp32s3_devkit', label: 'ESP32-S3 DevKitC-1',
          usb: { ports: [{ id: 'otg', label: 'USB OTG' }], port: 'otg' },
          auto_shutdown: { on: false, available: true },
        },
      });
    });
    await page.route('**/api/led', route => { ledGets++; return route.fulfill({ json: ledJson() }); });
    await page.goto('http://esp32.local/');
    await clickTab(page, 'board');
    await expect(page.locator('#board-name')).toHaveText('ESP32-S3 DevKitC-1');
    await expect(page.locator('#ledx-section')).toBeHidden();
    expect(boardGets).toBe(1);
    expect(ledGets).toBe(0);
  });

  test('the selects look like the other selects of the page', async ({ page }) => {
    await openLedSection(page);
    const reference = await page.locator('#time-zone').evaluate(el => {
      const s = getComputedStyle(el);
      return { font: s.fontFamily, appearance: s.appearance, image: s.backgroundImage };
    });
    const selects = page.locator('#ledx-section select');
    expect(await selects.count()).toBeGreaterThan(KEYS.length);
    for (const style of await selects.evaluateAll(els => els.map(el => {
      const s = getComputedStyle(el);
      return { font: s.fontFamily, appearance: s.appearance, image: s.backgroundImage };
    }))) {
      expect(style).toEqual(reference);
    }
  });

  test('the texts use American spelling, as the rest of the page', async ({ page }) => {
    await openLedSection(page);
    const texts = await page.locator('#ledx-section').evaluate(el => [
      el.textContent || '',
      ...Array.from(el.querySelectorAll('[aria-label]')).map(e => e.getAttribute('aria-label') || ''),
    ].join('\n'));
    expect(texts).not.toMatch(/colour/i);
  });

  test.describe('at 375 px', () => {
    test.use({ viewport: { width: 375, height: 800 } });

    test('every pattern select shows its whole label', async ({ page }) => {
      await openLedSection(page);
      const clipped = await page.locator('#ledx-list select').evaluateAll(els => els.flatMap(el => {
        const sel = el as HTMLSelectElement;
        const s = getComputedStyle(sel);
        const ctx = document.createElement('canvas').getContext('2d')!;
        ctx.font = `${s.fontSize} ${s.fontFamily}`;
        const room = sel.clientWidth - parseFloat(s.paddingLeft) - parseFloat(s.paddingRight);
        const label = sel.options[sel.selectedIndex].text;
        return ctx.measureText(label).width > room ? [label] : [];
      }));
      expect(clipped).toEqual([]);
    });

    test('the buttons fill the width and do not squeeze their label', async ({ page }) => {
      await openLedSection(page);
      const actions = await page.locator('.ledx-actions').boundingBox();
      const save = await page.locator('#ledx-save').boundingBox();
      expect(save!.width).toBeCloseTo(actions!.width, 0);

      // Find this board: the button goes under its text, as the brightness picker does
      const row = page.locator('.board-row', { has: page.locator('#ledx-locate') });
      const label = await row.locator('.board-label').boundingBox();
      const button = await page.locator('#ledx-locate').boundingBox();
      expect(button!.y).toBeGreaterThanOrEqual(label!.y + label!.height);
    });
  });
});
