import { test, expect, Page } from '@playwright/test';
import { serveIndex, serveUpdatePage } from './support/webui';

// US-155: firmware update check done by the browser. The board only answers GET
// /api/update (running version, release file of this board, setting); the page asks
// GitHub itself, so GitHub is simulated on the browser side (api.github.com routes).

const GITHUB_LATEST = 'https://api.github.com/repos/maverick1982/esp32-nut/releases/latest';
const RELEASE_PAGE = 'https://github.com/maverick1982/esp32-nut/releases/tag/v1.19.0';
const S3_FILE = 'esp32-nut-v1.19.0-esp32-s3-standard-ota.bin';
const S3_URL = 'https://github.com/maverick1982/esp32-nut/releases/download/v1.19.0/' + S3_FILE;

type Json = Record<string, unknown>;

function boardInfo(over: Json = {}): Json {
  return {
    current: 'v1.18.0',
    release_build: true,
    repo: 'maverick1982/esp32-nut',
    ota_asset_template: 'esp32-nut-{tag}-esp32-s3-standard-ota.bin',
    auto_check: true,
    ...over,
  };
}

function release(over: Json = {}): Json {
  return {
    tag_name: 'v1.19.0',
    draft: false,
    prerelease: false,
    published_at: '2026-12-02T10:15:00Z',
    html_url: RELEASE_PAGE,
    assets: [
      { name: 'esp32-nut-v1.19.0-esp32-p4-eth-ota.bin', browser_download_url: 'https://github.com/maverick1982/esp32-nut/releases/download/v1.19.0/esp32-nut-v1.19.0-esp32-p4-eth-ota.bin' },
      { name: S3_FILE, browser_download_url: S3_URL },
      { name: 'esp32-nut-v1.19.0-esp32-s3-standard.zip', browser_download_url: 'https://github.com/maverick1982/esp32-nut/releases/download/v1.19.0/esp32-nut-v1.19.0-esp32-s3-standard.zip' },
    ],
    ...over,
  };
}

type GithubReply = { status?: number; json?: unknown; headers?: Record<string, string>; abort?: boolean };

let info: Json;
let githubReply: GithubReply;
let githubRequests: number;
let posts: { url: string; body: unknown }[];
let postReply: { status: number; json: unknown };

// Every answer carries the CORS headers GitHub sends: the request is cross-origin
async function mockGithub(page: Page) {
  await page.route(GITHUB_LATEST, route => {
    githubRequests++;
    if (githubReply.abort) return route.abort();
    return route.fulfill({
      status: githubReply.status ?? 200,
      json: githubReply.json ?? {},
      headers: {
        'Access-Control-Allow-Origin': '*',
        'Access-Control-Expose-Headers': 'X-RateLimit-Reset',
        ...githubReply.headers,
      },
    });
  });
}

async function mockBoard(page: Page) {
  await page.route('**/api/update', route => route.fulfill({ json: info }));
  await page.route('**/api/update/*', route => {
    const req = route.request();
    posts.push({ url: new URL(req.url()).pathname, body: req.postDataJSON() });
    return route.fulfill({ status: postReply.status, json: postReply.json });
  });
  await page.route('**/api/system-status', route => route.fulfill({
    json: { version: info.current, wifi: { status: 'Home' }, ups: { status: 'Back-UPS' } },
  }));
}

// "YYYY-MM-DD HH:MM" in the browser's time zone of the check cached by the page.
// Waits for the cache entry: it is written when the check ends
async function cachedCheckTime(page: Page): Promise<string> {
  const key = 'esp32nut.release.maverick1982/esp32-nut';
  await page.waitForFunction(k => !!localStorage.getItem(k), key);
  return page.evaluate(k => {
    const d = new Date(JSON.parse(localStorage.getItem(k)!).checked_at);
    const p = (n: number) => String(n).padStart(2, '0');
    return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())} ${p(d.getHours())}:${p(d.getMinutes())}`;
  }, key);
}

// Opens the dashboard and waits until it has read /api/update (the check starts after it)
async function openDashboard(page: Page) {
  const read = page.waitForResponse(r => new URL(r.url()).pathname === '/api/update');
  await page.goto('http://esp32.local/');
  await read;
}

test.describe('Firmware update check from the browser', () => {
  test.beforeEach(async ({ page }) => {
    info = boardInfo();
    githubReply = { json: release() };
    githubRequests = 0;
    posts = [];
    postReply = { status: 200, json: { success: true } };
    await serveIndex(page);
    await serveUpdatePage(page);
    await mockBoard(page);
    await mockGithub(page);
  });

  test('dashboard shows a notice when a newer release exists', async ({ page }) => {
    await openDashboard(page);
    const banner = page.locator('#update-banner');
    await expect(banner).toBeVisible();
    await expect(banner).toHaveText('Firmware v1.19.0 is available. Open Firmware OTA to download it.');
    await expect(banner).toHaveAttribute('href', '/update');
    expect(githubRequests).toBe(1);
  });

  test('dashboard shows no notice when up to date', async ({ page }) => {
    info = boardInfo({ current: 'v1.19.0' });
    await openDashboard(page);
    await expect.poll(() => githubRequests).toBe(1);
    await expect(page.locator('#fw-version')).toHaveText('v1.19.0');
    await expect(page.locator('#update-banner')).toBeHidden();
  });

  test('dashboard does not ask GitHub for a dev build or with the check off', async ({ page }) => {
    info = boardInfo({ current: 'dev', release_build: false });
    await openDashboard(page);
    await expect(page.locator('#fw-version')).toHaveText('dev');
    await expect(page.locator('#update-banner')).toBeHidden();

    info = boardInfo({ auto_check: false });
    await openDashboard(page);
    await expect(page.locator('#fw-version')).toHaveText('v1.18.0');
    await expect(page.locator('#update-banner')).toBeHidden();
    expect(githubRequests).toBe(0);
  });

  test('the result is cached across reloads and pages, Check now asks again', async ({ page }) => {
    await openDashboard(page);
    await expect(page.locator('#update-banner')).toBeVisible();
    await openDashboard(page);
    await expect(page.locator('#update-banner')).toBeVisible();
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouLatest a')).toHaveText('v1.19.0');
    expect(githubRequests).toBe(1);

    // Same cached outcome, still valid, checked on 2 January 2020 at 08:05 local time
    await page.evaluate(() => {
      const key = 'esp32nut.release.maverick1982/esp32-nut';
      const entry = JSON.parse(localStorage.getItem(key)!);
      entry.checked_at = new Date(2020, 0, 2, 8, 5).getTime();
      localStorage.setItem(key, JSON.stringify(entry));
    });
    await page.reload();
    await expect(page.locator('#ouChecked')).toHaveText('2020-01-02 08:05');
    expect(githubRequests).toBe(1);

    await page.click('#btnCheckUpdate');
    await expect(page.locator('#ouChecked')).not.toHaveText('2020-01-02 08:05');
    await expect(page.locator('#ouChecked')).toHaveText(await cachedCheckTime(page));
    expect(githubRequests).toBe(2);
  });

  test('OTA page links the release file of this board, no install button', async ({ page }) => {
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouCurrent')).toHaveText('v1.18.0');
    await expect(page.locator('#ouLatest a')).toHaveText('v1.19.0');
    await expect(page.locator('#ouLatest a')).toHaveAttribute('href', RELEASE_PAGE);
    await expect(page.locator('#ouLatest')).toContainText('published 2026-12-02');
    await expect(page.locator('#ouChecked')).toHaveText(await cachedCheckTime(page));
    await expect(page.locator('#ouMsg')).toHaveText('Firmware v1.19.0 is available. Download the file for this board, then drop it below.');
    const download = page.locator('#ouDownload');
    await expect(download).toBeVisible();
    await expect(download).toHaveText('Download v1.19.0 for this board');
    await expect(download).toHaveAttribute('href', S3_URL);
    await expect(page.locator('#btnInstallUpdate')).toHaveCount(0);
    await expect(page.getByRole('button', { name: /install/i })).toHaveCount(0);
    expect(posts).toEqual([]);
  });

  test('OTA page: up to date, and a dev build is never offered an update', async ({ page }) => {
    info = boardInfo({ current: 'v1.19.0' });
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouMsg')).toHaveText('The firmware is up to date.');
    await expect(page.locator('#ouDownload')).toBeHidden();

    info = boardInfo({ current: 'dev', release_build: false });
    await page.reload();
    await expect(page.locator('#ouMsg')).toHaveText('This build has no release version, so it is never offered an update. Upload a firmware file below to change version.');
    await expect(page.locator('#ouLatest a')).toHaveText('v1.19.0');
    await expect(page.locator('#ouDownload')).toBeHidden();
  });

  test('OTA page with the check off uses no network until Check now', async ({ page }) => {
    info = boardInfo({ auto_check: false });
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouCurrent')).toHaveText('v1.18.0');
    await expect(page.locator('#ouChecked')).toHaveText('never');
    await expect(page.locator('#ouMsg')).toHaveText('');
    expect(githubRequests).toBe(0);

    await page.click('#btnCheckUpdate');
    await expect(page.locator('#ouDownload')).toHaveAttribute('href', S3_URL);
    expect(githubRequests).toBe(1);
  });

  test('release without a file for this board points to the release page', async ({ page }) => {
    githubReply = { json: release({ assets: [{ name: 'esp32-nut-v1.19.0-esp32-p4-eth-ota.bin', browser_download_url: 'https://github.com/x/y/releases/download/v1.19.0/p4.bin' }] }) };
    await page.goto('http://esp32.local/update');
    const msg = page.locator('#ouMsg');
    await expect(msg).toContainText('Firmware v1.19.0 is available, but the release has no file for this board.');
    await expect(msg.locator('a')).toHaveText('Open the release page');
    await expect(msg.locator('a')).toHaveAttribute('href', RELEASE_PAGE);
    await expect(page.locator('#ouDownload')).toBeHidden();

    // Build without release files: empty template, same message
    githubReply = { json: release() };
    info = boardInfo({ ota_asset_template: '' });
    await page.reload();
    await page.click('#btnCheckUpdate');
    await expect.poll(() => githubRequests).toBe(2);
    await expect(msg).toContainText('the release has no file for this board');
    await expect(page.locator('#ouDownload')).toBeHidden();
  });

  test('rate limit: message with the time, no retry on reload, Check now retries', async ({ page }) => {
    const reset = Math.floor(Date.now() / 1000) + 40 * 60;
    githubReply = { status: 403, json: { message: 'API rate limit exceeded' }, headers: { 'X-RateLimit-Reset': String(reset) } };
    await page.goto('http://esp32.local/update');
    const hhmm = await page.evaluate(ms => {
      const d = new Date(ms);
      return String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
    }, reset * 1000);
    await expect(page.locator('#ouMsg')).toHaveText('GitHub rate limit reached for this network. Try again after ' + hhmm + '.');
    await expect(page.locator('#dropzone')).toBeVisible();
    expect(githubRequests).toBe(1);

    await page.reload();
    await expect(page.locator('#ouMsg')).toContainText('rate limit');
    await openDashboard(page);
    await expect(page.locator('#update-banner')).toBeHidden();
    expect(githubRequests).toBe(1);

    githubReply = { json: release() };
    await page.goto('http://esp32.local/update');
    await page.click('#btnCheckUpdate');
    await expect(page.locator('#ouDownload')).toBeVisible();
    expect(githubRequests).toBe(2);
  });

  test('GitHub unreachable: message, and a manual upload still works', async ({ page }) => {
    githubReply = { abort: true };
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouMsg')).toHaveText('Could not reach GitHub from this browser. Check the internet connection and try again.');
    await expect(page.locator('#ouLatest')).toHaveText('--');
    await expect(page.locator('#ouDownload')).toBeHidden();

    await page.route('**/update', route => {
      if (route.request().method() === 'POST') {
        return route.fulfill({ status: 200, contentType: 'text/plain', body: 'OK' });
      }
      return route.fallback();
    });
    await page.locator('#fileInput').setInputFiles({
      name: 'firmware.bin', mimeType: 'application/octet-stream', buffer: Buffer.from([0xE9, 0x01, 0x02, 0x03]),
    });
    await expect(page.locator('#statusMessage')).toContainText('Update complete');
  });

  test("OTA page: the board's version cannot be read", async ({ page }) => {
    await page.route('**/api/update', route => route.fulfill({ status: 503, json: { error: 'Update check not available' } }));
    await page.goto('http://esp32.local/update');
    await expect(page.locator('#ouMsg')).toHaveText("Could not read the board's version.");
    await expect(page.locator('#btnCheckUpdate')).toBeDisabled();
    await expect(page.locator('#dropzone')).toBeVisible();
    expect(githubRequests).toBe(0);
  });

  test('Board Settings: the check switch is saved, and restored when saving fails', async ({ page }) => {
    await page.goto('http://esp32.local/');
    await page.locator('button.tab[data-target="board"]').click();
    const sw = page.locator('#fwcheck-on');
    await expect(page.locator('#fwcheck-section .board-name')).toHaveText('Check for updates when the Web UI opens');
    await expect(sw).toHaveAttribute('aria-label', 'Check for updates when the Web UI opens');
    await expect(sw).toBeChecked();
    await expect(page.locator('#fwcheck-state')).toHaveText('On');
    await page.locator('#fwcheck-section .switch').click();
    await expect(page.locator('#fwcheck-result')).toHaveText('✓ Update check off · saved');
    await expect(page.locator('#fwcheck-state')).toHaveText('Off');
    expect(posts).toEqual([{ url: '/api/update/settings', body: { auto_check: false } }]);

    postReply = { status: 500, json: { error: 'Failed to save settings' } };
    await page.locator('#fwcheck-section .switch').click();
    await expect(page.locator('#fwcheck-error-text')).toHaveText('Failed to save settings');
    await expect(sw).not.toBeChecked();
  });

  test('Board Settings: switch disabled when the setting cannot be read', async ({ page }) => {
    await page.route('**/api/update', route => route.fulfill({ status: 503, json: { error: 'Update check not available' } }));
    await page.goto('http://esp32.local/');
    await page.locator('button.tab[data-target="board"]').click();
    await expect(page.locator('#fwcheck-error')).toBeVisible();
    await expect(page.locator('#fwcheck-on')).toBeDisabled();
  });
});
