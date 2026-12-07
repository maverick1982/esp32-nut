import { test, expect, type Page } from '@playwright/test';
import * as fs from 'fs';
import { serveIndex } from './support/webui';

test.describe('System Logs View', () => {
  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
  });

  test('should display mocked system logs in the terminal', async ({ page }) => {
    // Intercept the API call to /api/logs (with or without ?after, US-128)
    await page.route('**/api/logs*', async (route) => {
      if (route.request().method() === 'GET') {
        await route.fulfill({
          status: 200,
          contentType: 'application/json',
          body: JSON.stringify([
            { id: 1, time: 1000, level: 'WARN', msg: 'Mocked warning message' }
          ])
        });
      } else {
        await route.continue();
      }
    });

    // 1. Navigate to /
    await page.goto('http://esp32.local/');

    // 2. Click on the "System Logs" tab
    await page.click('[data-target="logs"]');

    // 3. Wait for the terminal to update
    const terminalOutput = page.locator('#terminal-output');
    
    // Wait for the specific message to appear in the terminal
    await expect(terminalOutput).toContainText('Mocked warning message');

    // Verify the correct class is applied to the log line (e.g., span containing the log)
    const logLine = page.locator('.terminal-line', { hasText: 'Mocked warning message' });
    await expect(logLine.locator('.terminal-level-warn')).toBeVisible();
  });

  test('should pause and resume auto-refresh', async ({ page }) => {
    // 1. Navigate to /
    await page.goto('http://esp32.local/');

    // 2. Click on the "System Logs" tab
    await page.click('[data-target="logs"]');

    const toggleAutoRefresh = page.locator('#toggle-auto-refresh');
    const terminalOutput = page.locator('#terminal-output');

    // Assicurati che il toggle (label) sia visibile e l'input checkato di default
    const switchLabel = page.locator('.auto-refresh .switch');
    await expect(switchLabel).toBeVisible();
    await expect(toggleAutoRefresh).toBeChecked();

    // Clicca il toggle per spegnerlo (pause)
    await switchLabel.click();
    
    // Verifica che appaia il messaggio "Auto-refresh disabled"
    await expect(terminalOutput).toContainText('Auto-refresh disabled');

    // Cliccalo di nuovo per riaccenderlo (resume)
    await switchLabel.click();

    // Verifica che appaia "Auto-refresh enabled"
    await expect(terminalOutput).toContainText('Auto-refresh enabled');
  });

  test('should trigger USB diagnostics download', async ({ page }) => {
    await page.route('**/api/usb/dump', async route => {
      await route.fulfill({
        status: 200,
        headers: {
          'Content-Type': 'application/json',
          'Content-Disposition': 'attachment; filename="usb_diagnostics.json"'
        },
        body: JSON.stringify({ driver: "Generic", vid: "0x1234", pid: "0x5678" })
      });
    });

    await page.goto('http://esp32.local/');
    await page.click('[data-target="logs"]');

    const btnExportUsb = page.locator('#link-export-usb');
    await expect(btnExportUsb).toBeVisible();

    const requestPromise = page.waitForRequest(request => request.url().includes('/api/usb/dump'));
    await btnExportUsb.click();
    await requestPromise;

    const terminalOutput = page.locator('#terminal-output');
    await expect(terminalOutput).toContainText('Downloading USB diagnostics...');
  });
});

// US-118: board time ("board_time", time zone of Board Settings) in the terminal and in
// the export; without it the terminal rebuilds the time with the browser clock (issue #60).
// Since US-128 the terminal shows the date too: [YYYY-MM-DD hh:mm:ss]
type LogRow = { id: number; time: number; level: string; msg: string; board_time?: string };
type LogsReply = { uptime: number; rows: LogRow[] };

// GET /api/logs answers the replies in order, then repeats the last one. Each reply is the
// board buffer: ?after=<id> is applied as the board does (US-128): only the newer lines, or
// every line when the id is not below the next id of that boot (board restarted)
async function mockLogs(page: Page, replies: LogsReply[]): Promise<{ calls: () => number; afters: () => (number | null)[] }> {
  let calls = 0;
  const afters: (number | null)[] = [];
  await page.route('**/api/logs*', async (route) => {
    const reply = replies[Math.min(calls, replies.length - 1)];
    calls++;
    const param = new URL(route.request().url()).searchParams.get('after');
    const after = param === null ? null : Number(param);
    afters.push(after);
    const nextId = reply.rows.reduce((m, r) => Math.max(m, r.id), 0) + 1;
    const rows = after === null || after >= nextId ? reply.rows : reply.rows.filter(r => r.id > after);
    await route.fulfill({
      status: 200,
      contentType: 'application/json',
      headers: { 'X-Uptime-Ms': String(reply.uptime) },
      body: JSON.stringify(rows),
    });
  });
  return { calls: () => calls, afters: () => afters };
}

async function openLogs(page: Page) {
  await page.goto('http://esp32.local/');
  await page.click('[data-target="logs"]');
}

function timeOfLine(page: Page, msg: string) {
  return page.locator('.terminal-line', { hasText: msg }).locator('.terminal-time');
}

test.describe('System Logs board time (US-118)', () => {
  // A browser far from the board's time zone: its clock would give another hour
  test.use({ timezoneId: 'America/New_York' });

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
  });

  test('the terminal shows the board time, not the browser time', async ({ page }) => {
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:10Z'));
    await mockLogs(page, [{
      uptime: 60000,
      rows: [
        { id: 1, time: 1000, level: 'INFO', msg: 'Boot line', board_time: '2026-11-05T09:11:13.000+01:00' },
        { id: 2, time: 53000, level: 'WARN', msg: 'UPS on battery', board_time: '2026-11-05T09:12:03.007+01:00' },
      ],
    }]);

    await openLogs(page);

    await expect(timeOfLine(page, 'UPS on battery')).toHaveText('[2026-11-05 09:12:03]');
    // Written before the synchronization: its time comes from the uptime, on the board
    await expect(timeOfLine(page, 'Boot line')).toHaveText('[2026-11-05 09:11:13]');
    await expect(page.locator('.terminal-line', { hasText: 'UPS on battery' }).locator('.terminal-level-warn')).toBeVisible();
  });

  test('without the board time the terminal uses the browser clock as before', async ({ page }) => {
    // 03:12:10 in New York; the line was written 6 s before the list
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:10Z'));
    await mockLogs(page, [{
      uptime: 10000,
      rows: [{ id: 1, time: 4000, level: 'INFO', msg: 'No NTP yet' }],
    }]);

    await openLogs(page);

    await expect(timeOfLine(page, 'No NTP yet')).toHaveText('[2026-11-05 03:12:04]');
  });

  test('a line that comes after the synchronization gets the board time', async ({ page }) => {
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:10Z'));
    const first: LogRow = { id: 1, time: 4000, level: 'INFO', msg: 'Before sync' };
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: [first] },
      {
        uptime: 12000,
        rows: [
          { ...first, board_time: '2026-11-05T09:12:04.000+01:00' },
          { id: 2, time: 11500, level: 'INFO', msg: '[TIME] Synchronized', board_time: '2026-11-05T09:12:11.500+01:00' },
        ],
      },
    ]);

    await openLogs(page);
    await expect(timeOfLine(page, 'Before sync')).toHaveText('[2026-11-05 03:12:04]');
    await expect.poll(() => logs.calls()).toBeGreaterThan(0);
    await page.click('#btn-refresh');

    await expect(timeOfLine(page, '[TIME] Synchronized')).toHaveText('[2026-11-05 09:12:11]');
    // Shown once, by id: the line already in the terminal is not drawn again
    await expect(page.locator('.terminal-line', { hasText: 'Before sync' })).toHaveCount(1);
    await expect(timeOfLine(page, 'Before sync')).toHaveText('[2026-11-05 03:12:04]');
  });

  test('after a board restart the new lines are shown, with or without the board time', async ({ page }) => {
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:10Z'));
    await mockLogs(page, [
      {
        uptime: 50000,
        rows: [
          { id: 1, time: 1000, level: 'INFO', msg: 'Old boot', board_time: '2026-11-05T09:11:21.000+01:00' },
          { id: 2, time: 40000, level: 'INFO', msg: 'Old line', board_time: '2026-11-05T09:12:00.000+01:00' },
        ],
      },
      {
        uptime: 3000,
        rows: [
          { id: 1, time: 500, level: 'INFO', msg: 'New boot' },
        ],
      },
    ]);

    await openLogs(page);
    await expect(timeOfLine(page, 'Old line')).toHaveText('[2026-11-05 09:12:00]');
    await page.click('#btn-refresh');

    await expect(page.locator('#terminal-output')).toContainText('Device restarted');
    // No board time yet after the restart: browser clock, 2.5 s before the list
    await expect(timeOfLine(page, 'New boot')).toHaveText('[2026-11-05 03:12:07]');
  });

  test('a lines-lost line takes the board time of the line after it (US-128)', async ({ page }) => {
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:30Z'));
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: [{ id: 1, time: 1000, level: 'INFO', msg: 'First', board_time: '2026-11-05T09:12:00.000+01:00' }] },
      { uptime: 20000, rows: [{ id: 8, time: 19000, level: 'INFO', msg: 'After gap', board_time: '2026-11-05T09:12:18.000+01:00' }] },
    ]);

    await openLogs(page);
    await expect(timeOfLine(page, 'First')).toHaveText('[2026-11-05 09:12:00]');
    await expect.poll(() => logs.calls()).toBeGreaterThan(0);
    await page.click('#btn-refresh');

    await expect(timeOfLine(page, '6 lines lost')).toHaveText('[2026-11-05 09:12:18]');
  });

  // US-128: Download saves the lines of the page as a .log text file, no longer the JSON
  test('Download saves the accumulated lines as a .log file with the board time', async ({ page }) => {
    // 03:12 in New York when the file is downloaded
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:30Z'));
    await page.route('**/api/config', route => route.fulfill({
      json: { network: { hostname: { name: 'ups-lab', custom: 'ups-lab', default: 'esp32-nut' } } },
    }));
    const first: LogRow[] = [
      { id: 1, time: 1000, level: 'INFO', msg: 'Boot line', board_time: '2026-11-05T09:11:13.000+01:00' },
      { id: 2, time: 53000, level: 'WARN', msg: 'UPS on battery', board_time: '2026-11-05T09:12:03.007+01:00' },
    ];
    const logs = await mockLogs(page, [
      { uptime: 60000, rows: first },
      { uptime: 70000, rows: [...first, { id: 3, time: 65000, level: 'ERROR', msg: 'Third line', board_time: '2026-11-05T09:12:15.250+01:00' }] },
    ]);

    await openLogs(page);
    await expect(timeOfLine(page, 'UPS on battery')).toHaveText('[2026-11-05 09:12:03]');
    await expect.poll(() => logs.calls()).toBeGreaterThan(0);
    await page.click('#btn-refresh');
    await expect(timeOfLine(page, 'Third line')).toHaveText('[2026-11-05 09:12:15]');

    const downloading = page.waitForEvent('download');
    await page.click('#btn-download');
    const download = await downloading;

    expect(download.suggestedFilename()).toBe('ups-lab-2026-11-05-0312.log');
    const text = fs.readFileSync(await download.path(), 'utf8');
    expect(text).toBe(
      '2026-11-05 09:11:13.000 INFO  Boot line\n' +
      '2026-11-05 09:12:03.007 WARN  UPS on battery\n' +
      '2026-11-05 09:12:15.250 ERROR Third line\n');
    // No navigation to /api/logs any more
    await expect(page).toHaveURL('http://esp32.local/#logs');
    await expect(page.locator('#terminal-output')).toContainText('Logs downloaded: ups-lab-2026-11-05-0312.log');
  });

  test('Download turns the line breaks of a message into spaces (US-128)', async ({ page }) => {
    await mockLogs(page, [{
      uptime: 60000,
      rows: [{ id: 1, time: 1000, level: 'WARN', msg: 'first\nsecond\r\nthird\rfourth', board_time: '2026-11-05T09:11:13.000+01:00' }],
    }]);
    await openLogs(page);
    await expect(page.locator('#terminal-output')).toContainText('first');

    const downloading = page.waitForEvent('download');
    await page.click('#btn-download');
    const text = fs.readFileSync(await (await downloading).path(), 'utf8');

    expect(text).toBe('2026-11-05 09:11:13.000 WARN  first second third fourth\n');
  });

  test('without the hostname the file is named after esp32-nut (US-128)', async ({ page }) => {
    await page.clock.setFixedTime(new Date('2026-11-05T08:12:30Z'));
    await mockLogs(page, [{ uptime: 60000, rows: [{ id: 1, time: 1000, level: 'INFO', msg: 'Only line' }] }]);
    await openLogs(page);
    await expect(page.locator('#terminal-output')).toContainText('Only line');

    const downloading = page.waitForEvent('download');
    await page.click('#btn-download');

    expect((await downloading).suggestedFilename()).toBe('esp32-nut-2026-11-05-0312.log');
  });
});

// US-128: the System Log page follows the board like a serial monitor: it asks only for the
// lines after the last id, keeps them while the page is open (on every tab of the UI) and
// marks the lines it could not get
function rows(from: number, to: number): LogRow[] {
  const out: LogRow[] = [];
  for (let id = from; id <= to; id++) out.push({ id, time: id * 100, level: 'INFO', msg: `Line ${id}` });
  return out;
}

function lineMsgs(from: number, to: number): string[] {
  return rows(from, to).map(r => r.msg);
}

function terminalMsgs(page: Page): Promise<string[]> {
  return page.locator('#terminal-output .terminal-msg').allTextContents();
}

// One tick of the 2 s log poll, with the fake clock; the caller then waits for its outcome
async function nextPoll(page: Page, logs: { calls: () => number }) {
  const before = logs.calls();
  await page.clock.runFor(2000);
  await expect.poll(() => logs.calls()).toBeGreaterThan(before);
}

test.describe('System Logs continuous console (US-128)', () => {
  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    await page.clock.install();
  });

  test('lines keep coming while another tab is open, asked after the last id', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 3) },
      { uptime: 12000, rows: rows(1, 30) },
      { uptime: 14000, rows: rows(11, 60) },
    ]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect.poll(() => terminalMsgs(page)).toEqual(lineMsgs(1, 3));

    await page.click('[data-target="ups"]');
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(30);
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(60);

    await page.click('[data-target="logs"]');
    expect(await terminalMsgs(page)).toEqual(lineMsgs(1, 60));
    expect(logs.afters().slice(0, 3)).toEqual([null, 3, 30]);
  });

  test('more than 50 lines are all kept', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 50) },
      { uptime: 12000, rows: rows(51, 100) },
      { uptime: 14000, rows: rows(101, 150) },
    ]);
    await openLogs(page);
    for (const last of [50, 100, 150]) {
      await nextPoll(page, logs);
      await expect.poll(async () => (await terminalMsgs(page)).length).toBe(last);
    }
    expect(await terminalMsgs(page)).toEqual(lineMsgs(1, 150));
  });

  test('a gap in the ids becomes an "N lines lost" line', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 10) },
      { uptime: 60000, rows: rows(25, 30) },
    ]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(10);
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(17);

    expect(await terminalMsgs(page)).toEqual([...lineMsgs(1, 10), '14 lines lost', ...lineMsgs(25, 30)]);
    const lost = page.locator('.terminal-line', { hasText: '14 lines lost' });
    await expect(lost.locator('.terminal-level-warn')).toHaveCount(1);
  });

  test('the first list is the starting point: no lines lost when the page opens', async ({ page }) => {
    const logs = await mockLogs(page, [{ uptime: 10000, rows: rows(40, 89) }]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(50);
    await expect(page.locator('#terminal-output')).not.toContainText('lines lost');
  });

  test('after a restart seen from the uptime the whole buffer is asked again', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 50000, rows: rows(1, 2) },
      // ?after=2 would give only 3-5 of the new boot
      { uptime: 3000, rows: rows(1, 5) },
    ]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(2);
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output')).toContainText('Device restarted');
    await expect.poll(async () => (await terminalMsgs(page)).length).toBe(8);

    expect(await terminalMsgs(page)).toEqual([...lineMsgs(1, 2), 'Device restarted', ...lineMsgs(1, 5)]);
    expect(logs.afters().slice(0, 3)).toEqual([null, 2, null]);
  });

  // The limit was 10,000 in the spec; the measurement of TASK-09 set it to 5,000
  test('the terminal keeps at most 5,000 lines, dropping the oldest', async ({ page }) => {
    const logs = await mockLogs(page, [{ uptime: 10000, rows: rows(1, 5050) }]);
    await openLogs(page);
    await nextPoll(page, logs);

    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(5000);
    await expect(page.locator('#terminal-output .terminal-msg').first()).toHaveText('Line 51');
    await expect(page.locator('#terminal-output .terminal-msg').last()).toHaveText('Line 5050');
  });

  test('new lines scroll the terminal when it is at the bottom', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 100) },
      { uptime: 12000, rows: rows(101, 150) },
    ]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(100);
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(150);

    const gap = await page.locator('#terminal-output').evaluate(el => el.scrollHeight - el.scrollTop - el.clientHeight);
    expect(gap).toBeLessThanOrEqual(4);
  });

  test('new lines do not move the view of a user reading higher up', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 100) },
      { uptime: 12000, rows: rows(101, 150) },
    ]);
    await openLogs(page);
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(100);
    await page.locator('#terminal-output').evaluate(el => { el.scrollTop = 0; });
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(150);

    expect(await page.locator('#terminal-output').evaluate(el => el.scrollTop)).toBe(0);
  });

  test('lines dropped at the limit do not move the view of a user reading higher up', async ({ page }) => {
    const logs = await mockLogs(page, [
      { uptime: 10000, rows: rows(1, 5000) },
      { uptime: 12000, rows: rows(4951, 5050) },
    ]);
    // Message of the first line visible at the top of the terminal
    const topLine = () => page.locator('#terminal-output').evaluate(el => {
      const top = el.getBoundingClientRect().top;
      for (const line of Array.from(el.children)) {
        if (line.getBoundingClientRect().bottom > top + 1) return line.querySelector('.terminal-msg')!.textContent;
      }
      return null;
    });
    await openLogs(page);
    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(5000);
    await page.locator('#terminal-output').evaluate(el => { el.scrollTop = el.scrollHeight / 2; });
    const before = Number((await topLine())!.replace('Line ', ''));

    await nextPoll(page, logs);
    await expect(page.locator('#terminal-output .terminal-msg').last()).toHaveText('Line 5050');
    await expect(page.locator('#terminal-output .terminal-line')).toHaveCount(5000);

    const after = Number((await topLine())!.replace('Line ', ''));
    expect(Math.abs(after - before)).toBeLessThanOrEqual(1);
  });

  test('an expired session goes to the login page', async ({ page }) => {
    let calls = 0;
    await page.route('**/api/logs*', route => { calls++; return route.fulfill({ status: 401, json: { error: 'unauthorized' } }); });
    await page.route('**/login*', route => route.fulfill({ status: 200, contentType: 'text/html', body: '<html>login</html>' }));
    await openLogs(page);
    await page.clock.runFor(2000);

    await expect(page).toHaveURL(/\/login\?expired=1$/);
    expect(calls).toBe(1);
  });
});

// US-119: "Export USB Diagnostics" first asks the board to read the reports the poll has not
// cached (POST /api/usb/dump/read), follows the read (GET) and then downloads /api/usb/dump
type DiagRead = { state: string; total: number; done: number; read: number; empty: number; failed: number };

const diagState = (state: string, total: number, done: number, read = done, empty = 0, failed = 0): DiagRead =>
  ({ state, total, done, read, empty, failed });

// POST answers postStatus (with postReply as body); each GET answers the next reply, then the
// last one again
async function mockDiagRead(page: Page, postStatus: number, postReply: object, gets: DiagRead[]) {
  const calls = { posts: 0, gets: 0, dumps: 0 };
  await page.route('**/api/usb/dump/read', async (route) => {
    if (route.request().method() === 'POST') {
      calls.posts++;
      await route.fulfill({ status: postStatus, json: postReply });
      return;
    }
    const reply = gets[Math.min(calls.gets, gets.length - 1)];
    calls.gets++;
    await route.fulfill({ status: 200, json: reply });
  });
  await page.route('**/api/usb/dump', async (route) => {
    calls.dumps++;
    await route.fulfill({
      status: 200,
      headers: { 'Content-Disposition': 'attachment; filename="usb_diagnostics.json"' },
      json: { driver: 'Generic', export_read: { state: 'done' } },
    });
  });
  return calls;
}

test.describe('Export USB Diagnostics with the on-demand read (US-119)', () => {
  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
  });

  test('reads the reports, shows the outcome, then downloads the export', async ({ page }) => {
    const calls = await mockDiagRead(page, 202, diagState('reading', 0, 0),
      [diagState('reading', 41, 10), diagState('done', 41, 41, 39, 1, 1)]);
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await dump;

    const terminal = page.locator('#terminal-output');
    await expect(terminal).toContainText('Reading USB reports for the export...');
    await expect(terminal).toContainText('Read 41 USB reports (1 empty, 1 failed)');
    await expect(terminal).toContainText('Downloading USB diagnostics...');
    expect(calls.posts).toBe(1);
    expect(calls.gets).toBeGreaterThanOrEqual(2);
    // In order: read, outcome, download
    const text = await terminal.innerText();
    expect(text.indexOf('Reading USB reports')).toBeLessThan(text.indexOf('Read 41 USB reports'));
    expect(text.indexOf('Read 41 USB reports')).toBeLessThan(text.indexOf('Downloading USB diagnostics'));
  });

  test('an interrupted read says so and the export is downloaded anyway', async ({ page }) => {
    const calls = await mockDiagRead(page, 202, diagState('reading', 0, 0),
      [diagState('interrupted', 41, 12, 11, 1, 0)]);
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await dump;

    const terminal = page.locator('#terminal-output');
    await expect(terminal).toContainText('USB link interrupted: export with the reports read so far');
    await expect(terminal).toContainText('Downloading USB diagnostics...');
    expect(calls.dumps).toBe(1);
  });

  test('a UPS disconnected during the read is named, and the export is downloaded anyway', async ({ page }) => {
    // The board forgets the read at the disconnection: the state goes back to idle
    const calls = await mockDiagRead(page, 202, diagState('reading', 0, 0),
      [diagState('reading', 41, 5), diagState('idle', 0, 0)]);
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await dump;

    const terminal = page.locator('#terminal-output');
    await expect(terminal).toContainText('UPS disconnected during the read: export without the read');
    await expect(terminal).toContainText('Downloading USB diagnostics...');
    expect(calls.dumps).toBe(1);
  });

  test('a status error stops the wait with its own message', async ({ page }) => {
    let dumps = 0;
    await page.route('**/api/usb/dump/read', route =>
      route.request().method() === 'POST'
        ? route.fulfill({ status: 202, json: diagState('reading', 0, 0) })
        : route.fulfill({ status: 500, json: { error: 'internal' } }));
    await page.route('**/api/usb/dump', route => { dumps++; return route.fulfill({ json: {} }); });
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await dump;

    await expect(page.locator('#terminal-output'))
      .toContainText('USB read status not available: export with the reports read so far');
    expect(dumps).toBe(1);
  });

  test('a read still running after 60 s is downloaded with what it has', async ({ page }) => {
    await page.clock.install();
    const calls = await mockDiagRead(page, 202, diagState('reading', 0, 0), [diagState('reading', 41, 3)]);
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await expect.poll(() => calls.gets).toBeGreaterThan(0);
    // 60 s of status polls, without waiting them for real
    for (let i = 0; i < 130 && calls.dumps === 0; i++) await page.clock.runFor(500);
    await dump;

    await expect(page.locator('#terminal-output'))
      .toContainText('USB read still running after 60 s: export with the reports read so far');
    expect(calls.posts).toBe(1);
  });

  test('without a UPS ready (503) the export is downloaded at once', async ({ page }) => {
    const calls = await mockDiagRead(page, 503, { error: 'UPS not ready' }, [diagState('idle', 0, 0)]);
    await openLogs(page);

    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await page.click('#link-export-usb');
    await dump;

    await expect(page.locator('#terminal-output')).toContainText('Downloading USB diagnostics...');
    expect(calls.posts).toBe(1);
    expect(calls.gets).toBe(0);
  });

  test('a second click during the read sends no other request', async ({ page }) => {
    // The read stays "reading" for a few GETs
    const calls = await mockDiagRead(page, 202, diagState('reading', 0, 0), [
      diagState('reading', 5, 1), diagState('reading', 5, 2), diagState('reading', 5, 3),
      diagState('done', 5, 5),
    ]);
    await openLogs(page);

    const link = page.locator('#link-export-usb');
    const dump = page.waitForRequest(r => r.url().endsWith('/api/usb/dump'));
    await link.click();
    await expect(link).toHaveClass(/disabled/);
    // pointer-events: none, so force the click as a user insisting on it
    await link.click({ force: true });
    await link.dispatchEvent('click');
    await dump;

    await expect(page.locator('#terminal-output')).toContainText('Read 5 USB reports (0 empty, 0 failed)');
    expect(calls.posts).toBe(1);
    expect(calls.dumps).toBe(1);
    await expect(link).not.toHaveClass(/disabled/);
  });

  test('an expired session (401) goes to the login page without downloading', async ({ page }) => {
    let dumps = 0;
    await page.route('**/api/usb/dump/read', route =>
      route.fulfill({ status: 401, json: { error: 'unauthorized' } }));
    await page.route('**/api/usb/dump', route => { dumps++; return route.fulfill({ json: {} }); });
    await page.route('**/login*', route => route.fulfill({ status: 200, contentType: 'text/html', body: '<html>login</html>' }));
    await openLogs(page);

    await page.click('#link-export-usb');
    await expect(page).toHaveURL(/\/login\?expired=1$/);
    expect(dumps).toBe(0);
  });
});
