import { test, expect, Page } from '@playwright/test';
import { serveIndex, clickTab } from './support/webui';

// US-168: MQTT tab (broker of every MQTT use). GET/POST /api/mqtt are mocked; the
// password is never part of a GET answer, has_password says whether one is saved.

type State = 'idle' | 'connecting' | 'connected' | 'error';
type IdleReason = '' | 'nothing_to_publish' | 'not_configured' | 'not_connected';

interface Broker {
  host: string;
  port: number;
  username: string;
  has_password: boolean;
  base_topic: string;
  default_base_topic: string;
  // US-169
  publish_state?: boolean;
  state_interval?: number;
  // US-170
  ha_discovery?: boolean;
  ha_prefix?: string;
  default_ha_prefix?: string;
}

interface Status {
  state: State;
  idle_reason: IdleReason;
  broker: string;
  client_id: string;
  published: number;
  failed: number;
  error: string;
  uses: string[];
  // US-169: the last UPS state publish
  state_last_s?: number | null;
  ups_available?: boolean;
  state_status?: string;
  state_vars?: number;
  // US-170: entities published under the current prefix
  ha_entities?: number;
  // US-174: a removal of Home Assistant entities waits for the broker
  ha_cleanup_pending?: boolean;
}

interface Mock {
  mqtt: Broker;
  status: Status;
  posts: any[];
  /** GET answers sent */
  answers: any[];
  postStatus: number;
  postBody: any;
}

const DEFAULT_BASE = 'esp32-nut/ESP32-S3-A1B2C3';

function newMock(): Mock {
  return {
    mqtt: {
      host: '', port: 1883, username: '', has_password: false, base_topic: DEFAULT_BASE, default_base_topic: DEFAULT_BASE,
      publish_state: false, state_interval: 30,
      ha_discovery: false, ha_prefix: 'homeassistant', default_ha_prefix: 'homeassistant',
    },
    status: {
      state: 'idle', idle_reason: 'not_configured', broker: '', client_id: 'ESP32-S3-A1B2C3',
      published: 0, failed: 0, error: '', uses: [],
      state_last_s: null, ups_available: true, state_status: '', state_vars: 0, ha_entities: 0,
      ha_cleanup_pending: false,
    },
    posts: [],
    answers: [],
    postStatus: 200,
    postBody: { success: true },
  };
}

async function routeMqtt(page: Page, mock: Mock): Promise<void> {
  await page.route('**/api/mqtt', async route => {
    const req = route.request();
    if (req.method() === 'GET') {
      const json = {
        mqtt: mock.mqtt, status: mock.status,
        limits: { host_max: 63, topic_max: 64, user_max: 64, password_max: 64, state_interval_min: 10, state_interval_max: 3600,
          ha_prefix_max: 64 },
      };
      mock.answers.push(json);
      return route.fulfill({ json, headers: { 'Cache-Control': 'no-store' } });
    }
    if (req.method() === 'POST') {
      const body = JSON.parse(req.postData() || '{}');
      mock.posts.push(body);
      if (mock.postStatus !== 200) return route.fulfill({ status: mock.postStatus, json: mock.postBody });
      const m = body.mqtt || {};
      const hadPassword = mock.mqtt.has_password;
      mock.mqtt = {
        ...mock.mqtt,
        host: m.host ?? mock.mqtt.host,
        port: m.port ?? mock.mqtt.port,
        username: m.username ?? mock.mqtt.username,
        base_topic: m.base_topic ?? mock.mqtt.base_topic,
        has_password: m.remove_password === true ? false : (hadPassword || (typeof m.password === 'string' && m.password !== '')),
        publish_state: m.publish_state ?? mock.mqtt.publish_state,
        state_interval: m.state_interval ?? mock.mqtt.state_interval,
        ha_discovery: m.ha_discovery ?? mock.mqtt.ha_discovery,
        ha_prefix: m.ha_prefix ?? mock.mqtt.ha_prefix,
      };
      // US-169: switching the UPS state on starts the client, which connects; US-170: the
      // discovery is a use only with the UPS state on
      const uses = mock.status.uses.filter(u => u !== 'state' && u !== 'discovery')
        .concat(mock.mqtt.publish_state ? ['state'] : [])
        .concat(mock.mqtt.publish_state && mock.mqtt.ha_discovery ? ['discovery'] : []);
      const running = uses.length > 0;
      mock.status = {
        ...mock.status,
        uses,
        state: running && mock.status.state === 'idle' ? 'connected' : mock.status.state,
        idle_reason: running ? '' : (mock.status.state === 'idle' ? 'nothing_to_publish' : mock.status.idle_reason),
        broker: `${mock.mqtt.host}:${mock.mqtt.port}`,
      };
      return route.fulfill({ json: { success: true } });
    }
    return route.fallback();
  });
}

async function openMqtt(page: Page): Promise<void> {
  await page.goto('http://esp32.local/');
  await clickTab(page, 'mqtt');
  await expect(page.locator('#content-mqtt')).toHaveClass(/active/);
}

function configured(mock: Mock): void {
  mock.mqtt = { ...mock.mqtt, host: '192.168.1.10', username: 'esp32nut', has_password: true };
  mock.status = { ...mock.status, idle_reason: 'nothing_to_publish', broker: '192.168.1.10:1883' };
}

test.describe('MQTT tab (US-168)', () => {
  let mock: Mock;

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    mock = newMock();
    await routeMqtt(page, mock);
  });

  test('the MQTT tab comes right after NUT Server', async ({ page }) => {
    await page.goto('http://esp32.local/');
    const targets = await page.locator('nav button.tab').evaluateAll(els => els.map(e => e.getAttribute('data-target')));
    expect(targets.indexOf('mqtt')).toBe(targets.indexOf('nut') + 1);
    await clickTab(page, 'mqtt');
    await expect(page.locator('.page-title')).toHaveText('MQTT');
  });

  test('configures the broker without a restart; the password never comes back', async ({ page }) => {
    await openMqtt(page);

    // Defaults: no broker, base topic of the device id, no password
    await expect(page.locator('#mqtt-host')).toHaveValue('');
    await expect(page.locator('#mqtt-port')).toHaveValue('1883');
    await expect(page.locator('#mqtt-base-topic')).toHaveValue(DEFAULT_BASE);
    await expect(page.locator('#mqtt-topic-log')).toHaveText(`${DEFAULT_BASE}/log`);
    await expect(page.locator('#mqtt-topic-av')).toHaveText(`${DEFAULT_BASE}/availability`);
    await expect(page.locator('#mqtt-password-state')).toHaveText('No password set.');
    await expect(page.locator('#mqtt-client-id')).toHaveText('ESP32-S3-A1B2C3');
    await expect(page.locator('#mqtt-broker')).toHaveText('—');
    // No general on/off switch in the tab: the only switches are the UPS state use (US-169)
    // and the Home Assistant discovery (US-170)
    await expect(page.locator('#content-mqtt input[type="checkbox"]:not(#mqtt-state-on):not(#mqtt-ha-on)')).toHaveCount(0);

    await page.fill('#mqtt-host', '192.168.1.10');
    await expect(page.locator('#mqtt-host-count')).toHaveText('12/63');
    await page.fill('#mqtt-username', 'esp32nut');
    await page.fill('#mqtt-password', 's3cret');
    await page.click('#btn-save-mqtt');

    await expect(page.locator('#mqtt-result')).toContainText('Saved');
    expect(mock.posts).toEqual([{
      mqtt: { host: '192.168.1.10', port: 1883, username: 'esp32nut', password: 's3cret', base_topic: DEFAULT_BASE },
    }]);
    for (const a of mock.answers) expect(JSON.stringify(a)).not.toContain('s3cret');

    // Read again after the save: idle until a use is on, password saved, field empty
    await expect(page.locator('#mqtt-password-state')).toContainText('Password saved');
    await expect(page.locator('#mqtt-password')).toHaveValue('');
    await expect(page.locator('#mqtt-broker')).toHaveText('192.168.1.10:1883');
    await expect(page.locator('#mqtt-badge')).toHaveClass(/link-badge idle/);
    await expect(page.locator('#mqtt-badge .badge-text')).toHaveText('Idle');
    await expect(page.locator('#mqtt-badge-sub')).toHaveText('nothing to publish');
    await expect(page.locator('#mqtt-uses-list')).toHaveText('none');
  });

  test('an empty password keeps the saved one; clearing the username removes it', async ({ page }) => {
    configured(mock);
    await openMqtt(page);
    await expect(page.locator('#mqtt-username')).toHaveValue('esp32nut');
    await expect(page.locator('#mqtt-password-state')).toContainText('Password saved');

    await page.fill('#mqtt-base-topic', 'home/ups');
    await page.click('#btn-save-mqtt');
    await expect(page.locator('#mqtt-result')).toContainText('Saved');
    expect(mock.posts[0].mqtt).not.toHaveProperty('password');
    expect(mock.posts[0].mqtt).not.toHaveProperty('remove_password');
    expect(mock.posts[0].mqtt.base_topic).toBe('home/ups');
    await expect(page.locator('#mqtt-topic-log')).toHaveText('home/ups/log');

    await page.fill('#mqtt-username', '');
    await page.click('#btn-save-mqtt');
    await expect.poll(() => mock.posts.length).toBe(2);
    expect(mock.posts[1].mqtt.username).toBe('');
    expect(mock.posts[1].mqtt.remove_password).toBe(true);
    await expect(page.locator('#mqtt-password-state')).toHaveText('No password set.');
  });

  test('client-side validation blocks the POST', async ({ page }) => {
    await openMqtt(page);
    const error = page.locator('#mqtt-error');

    await page.click('#btn-save-mqtt');
    await expect(error).toBeVisible();
    await expect(error).toContainText('Host required');
    await expect(page.locator('#f-mqtt-host')).toHaveClass(/invalid/);

    await page.fill('#mqtt-host', 'bad host');
    await expect(error).toBeHidden();
    await page.click('#btn-save-mqtt');
    await expect(error).toContainText('IP address or a host name');

    await page.fill('#mqtt-host', '192.168.1.10');
    await page.fill('#mqtt-port', '70000');
    await page.click('#btn-save-mqtt');
    await expect(error).toContainText('Port must be 1 to 65535');
    await expect(page.locator('#f-mqtt-port')).toHaveClass(/invalid/);

    await page.fill('#mqtt-port', '1883');
    await page.fill('#mqtt-base-topic', 'esp32-nut/#');
    await page.click('#btn-save-mqtt');
    await expect(error).toContainText('cannot contain + or #');
    await expect(page.locator('#f-mqtt-base-topic')).toHaveClass(/invalid/);

    expect(mock.posts).toHaveLength(0);
  });

  test('a 400 of the firmware shows its message on the field it names', async ({ page }) => {
    mock.postStatus = 400;
    mock.postBody = { error: 'Invalid base topic', field: 'base_topic' };
    await openMqtt(page);
    await page.fill('#mqtt-host', '192.168.1.10');
    await page.click('#btn-save-mqtt');
    await expect(page.locator('#mqtt-error')).toContainText('Invalid base topic');
    await expect(page.locator('#f-mqtt-base-topic')).toHaveClass(/invalid/);
    await expect(page.locator('#f-mqtt-host')).not.toHaveClass(/invalid/);
  });

  const STATES: { name: string; status: Partial<Status>; badge: string; text: string; sub: string; problem: string; warn: boolean }[] = [
    { name: 'connected', status: { state: 'connected', idle_reason: '', published: 1285, uses: ['log'] },
      badge: 'connected', text: 'Connected', sub: '', problem: '', warn: false },
    { name: 'connecting', status: { state: 'connecting', idle_reason: '', uses: ['log'] },
      badge: 'connecting', text: 'Connecting', sub: '', problem: 'Waiting for the broker at 192.168.1.10:1883', warn: true },
    { name: 'error', status: { state: 'error', idle_reason: '', failed: 17, uses: ['log'], error: 'Connection refused: bad username or password' },
      badge: 'down', text: 'Error', sub: 'retrying', problem: 'Last error: Connection refused: bad username or password', warn: false },
    { name: 'idle in AP mode', status: { state: 'idle', idle_reason: 'not_connected', uses: ['log'] },
      badge: 'idle', text: 'Idle', sub: 'not connected', problem: '', warn: false },
  ];
  for (const s of STATES) {
    test(`connection state "${s.name}"`, async ({ page }) => {
      configured(mock);
      mock.status = { ...mock.status, ...s.status };
      await openMqtt(page);

      await expect(page.locator('#mqtt-badge')).toHaveClass(new RegExp(`link-badge ${s.badge}`));
      await expect(page.locator('#mqtt-badge .badge-text')).toHaveText(s.text);
      await expect(page.locator('#mqtt-badge-sub')).toHaveText(s.sub);
      const problem = page.locator('#mqtt-problem');
      if (s.problem) {
        await expect(problem).toBeVisible();
        await expect(problem).toContainText(s.problem);
        if (s.warn) await expect(problem).toHaveClass(/warn/);
        else await expect(problem).not.toHaveClass(/warn/);
      } else {
        await expect(problem).toBeHidden();
      }
      // The unencrypted notice is always there
      await expect(page.locator('#content-mqtt')).toContainText('without TLS');
      // Used by: the log output, with the way to it
      await expect(page.locator('#mqtt-uses-list')).toContainText('Logs');
    });
  }

  test('"Used by" leads to the MQTT section of Remote logging', async ({ page }) => {
    configured(mock);
    mock.status = { ...mock.status, state: 'connected', idle_reason: '', uses: ['log'] };
    await openMqtt(page);
    await page.locator('#mqtt-uses-list [data-goto="mqtt-log-section"]').click();
    await expect(page.locator('#content-logs')).toHaveClass(/active/);
    await expect(page.locator('#mqtt-log-section')).toBeInViewport();
  });

  test('state refreshed every 10 s while the tab is open, the form left as typed', async ({ page }) => {
    await page.clock.install();
    configured(mock);
    await openMqtt(page);
    await expect(page.locator('#mqtt-badge .badge-text')).toHaveText('Idle');
    await page.fill('#mqtt-host', 'mqtt.lan');

    mock.status = { ...mock.status, state: 'connected', idle_reason: '', published: 7, uses: ['log'] };
    await page.clock.runFor(10_000);
    await expect(page.locator('#mqtt-badge .badge-text')).toHaveText('Connected');
    await expect(page.locator('#mqtt-published')).toHaveText('7');
    await expect(page.locator('#mqtt-host')).toHaveValue('mqtt.lan');
  });
});

// US-169: UPS state section of the MQTT tab. Same GET/POST /api/mqtt, with publish_state,
// state_interval and the stats of the last publish in "status"
test.describe('MQTT tab, UPS state (US-169)', () => {
  let mock: Mock;

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    mock = newMock();
    await routeMqtt(page, mock);
  });

  test('turns the UPS state on: the POST carries only its two fields, "Used by" names it', async ({ page }) => {
    configured(mock);
    mock.status = { ...mock.status, state: 'idle', idle_reason: 'nothing_to_publish', uses: [] };
    await openMqtt(page);

    await expect(page.locator('#mqtt-state-on')).not.toBeChecked();
    await expect(page.locator('#mqtt-state-on-state')).toHaveText('Off');
    await expect(page.locator('#mqtt-state-interval')).toHaveValue('30');
    await expect(page.locator('#mqtt-state-badge .badge-text')).toHaveText('Off');
    await expect(page.locator('#mqtt-state-last')).toHaveText('never');
    await expect(page.locator('#mqtt-topic-status')).toHaveText(`${DEFAULT_BASE}/status`);
    await expect(page.locator('#mqtt-topic-state')).toHaveText(`${DEFAULT_BASE}/state`);
    await expect(page.locator('#mqtt-topic-upsconn')).toHaveText(`${DEFAULT_BASE}/ups_connected`);

    await page.locator('#mqtt-state-row .switch').click();
    await expect(page.locator('#mqtt-state-on-state')).toHaveText('On');
    await page.click('#btn-save-mqtt-state');

    await expect(page.locator('#mqtt-state-result')).toContainText('Saved');
    // The UPS state form, with the Home Assistant discovery of the same form (US-170)
    expect(mock.posts).toEqual([{
      mqtt: { publish_state: true, state_interval: 30, ha_discovery: false, ha_prefix: 'homeassistant' },
    }]);
    await expect(page.locator('#mqtt-state-badge .badge-text')).toHaveText('Publishing');
    await expect(page.locator('#mqtt-uses-list')).toContainText('UPS state (below)');
    await expect(page.locator('#mqtt-uses-list')).not.toContainText('Logs');
    // The broker form is not touched
    await expect(page.locator('#mqtt-host')).toHaveValue('192.168.1.10');
    await expect(page.locator('#mqtt-result')).toHaveText('');
  });

  test('independent of the logs: both uses listed, each with its own link', async ({ page }) => {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true };
    mock.status = { ...mock.status, state: 'connected', idle_reason: '', uses: ['log', 'state'], state_last_s: 5 };
    await openMqtt(page);
    await expect(page.locator('#mqtt-uses-list [data-goto="mqtt-log-section"]')).toBeVisible();
    await page.locator('#mqtt-uses-list [data-goto="mqtt-state-section"]').click();
    await expect(page.locator('#mqtt-state-section')).toBeInViewport();
  });

  for (const bad of ['9', '3601', '', 'abc']) {
    test(`interval "${bad}" is refused in the browser, no POST`, async ({ page }) => {
      configured(mock);
      await openMqtt(page);
      await page.fill('#mqtt-state-interval', bad);
      await page.click('#btn-save-mqtt-state');
      await expect(page.locator('#mqtt-state-error-text')).toHaveText('Publish interval must be 10 to 3600 seconds');
      await expect(page.locator('#f-mqtt-state-interval')).toHaveClass(/invalid/);
      await expect(page.locator('#mqtt-state-interval')).toBeFocused();
      expect(mock.posts).toEqual([]);
      // Typing clears the error
      await page.fill('#mqtt-state-interval', '60');
      await expect(page.locator('#mqtt-state-error')).toBeHidden();
    });
  }

  test('a 400 of the firmware is shown on the interval field', async ({ page }) => {
    configured(mock);
    await openMqtt(page);
    mock.postStatus = 400;
    mock.postBody = { error: 'Invalid interval', field: 'state_interval' };
    await page.fill('#mqtt-state-interval', '45');
    await page.click('#btn-save-mqtt-state');
    await expect(page.locator('#mqtt-state-error-text')).toHaveText('Invalid interval');
    await expect(page.locator('#f-mqtt-state-interval')).toHaveClass(/invalid/);
    await expect(page.locator('#mqtt-state-result')).toHaveText('');
  });

  test('without a broker: switch and interval disabled, the note leads to the Broker form', async ({ page }) => {
    await openMqtt(page);
    await expect(page.locator('#mqtt-state-nobroker')).toBeVisible();
    await expect(page.locator('#mqtt-state-status')).toBeHidden();
    await expect(page.locator('#mqtt-state-on')).toBeDisabled();
    await expect(page.locator('#mqtt-state-interval')).toBeDisabled();
    await expect(page.locator('#btn-save-mqtt-state')).toBeDisabled();
    await page.locator('#mqtt-state-nobroker [data-goto="mqtt-broker-section"]').click();
    await expect(page.locator('#mqtt-broker-section')).toBeInViewport();
  });

  test('last publish, status and variables from the stats; never before the first', async ({ page }) => {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true, state_interval: 60 };
    mock.status = {
      ...mock.status, state: 'connected', idle_reason: '', uses: ['state'],
      state_last_s: 12, ups_available: true, state_status: 'OL CHRG', state_vars: 44,
    };
    await openMqtt(page);
    await expect(page.locator('#mqtt-state-last')).toHaveText('12 s ago');
    await expect(page.locator('#mqtt-state-last-sub')).toHaveText('OL CHRG · 44 variables');
    await expect(page.locator('#mqtt-state-connected')).toHaveText('true');
    await expect(page.locator('#mqtt-state-now')).toHaveText('OL CHRG');
    await expect(page.locator('#mqtt-state-vars')).toHaveText('44');
    await expect(page.locator('#mqtt-state-every')).toHaveText('60 s');
    await expect(page.locator('#mqtt-state-badge-sub')).toHaveText('every 60 s and on each status change');
    await expect(page.locator('#mqtt-state-problem')).toBeHidden();

    mock.status = { ...mock.status, state_last_s: null, state_status: '', state_vars: 0 };
    await page.click('#btn-mqtt-refresh');
    await expect(page.locator('#mqtt-state-last')).toHaveText('never');
    await expect(page.locator('#mqtt-state-last-sub')).toHaveText('');
  });

  test('UPS not available: ups_connected false and the note, no values', async ({ page }) => {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true };
    mock.status = {
      ...mock.status, state: 'connected', idle_reason: '', uses: ['state'],
      state_last_s: 300, ups_available: false, state_status: '', state_vars: 0,
    };
    await openMqtt(page);
    await expect(page.locator('#mqtt-state-badge .badge-text')).toHaveText('No UPS');
    await expect(page.locator('#mqtt-state-connected')).toHaveText('false');
    await expect(page.locator('#mqtt-state-connected')).toHaveClass('bad');
    await expect(page.locator('#mqtt-state-now')).toHaveText('—');
    await expect(page.locator('#mqtt-state-problem-text')).toHaveText(
      'UPS not connected or its data are stale: ups_connected is false, no state published.');
  });

  test('waiting for the broker: badge and note', async ({ page }) => {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true };
    mock.status = { ...mock.status, state: 'connecting', idle_reason: '', uses: ['state'] };
    await openMqtt(page);
    await expect(page.locator('#mqtt-state-badge .badge-text')).toHaveText('Waiting for broker');
    await expect(page.locator('#mqtt-state-problem-text')).toContainText('Waiting for the broker at 192.168.1.10:1883');
  });

  test('the 10 s refresh leaves the UPS state form as typed', async ({ page }) => {
    await page.clock.install();
    configured(mock);
    await openMqtt(page);
    await page.fill('#mqtt-state-interval', '120');
    mock.status = { ...mock.status, state: 'connected', idle_reason: '', uses: ['log'] };
    await page.clock.runFor(10_000);
    await expect(page.locator('#mqtt-badge .badge-text')).toHaveText('Connected');
    await expect(page.locator('#mqtt-state-interval')).toHaveValue('120');
  });

  test('usable at 390 px: no horizontal scroll', async ({ page }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true };
    mock.status = { ...mock.status, state: 'connected', idle_reason: '', uses: ['log', 'state'], state_last_s: 4,
      ups_available: true, state_status: 'OL', state_vars: 30 };
    await openMqtt(page);
    await page.locator('#mqtt-state-section').scrollIntoViewIfNeeded();
    await expect(page.locator('#btn-save-mqtt-state')).toBeVisible();
    const spill = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
    expect(spill).toBeLessThanOrEqual(0);
  });
});

// US-170: Home Assistant discovery, in the UPS state form and saved with it
test.describe('MQTT tab, Home Assistant discovery (US-170)', () => {
  let mock: Mock;

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    mock = newMock();
    await routeMqtt(page, mock);
  });

  function stateOn(): void {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, publish_state: true };
    mock.status = { ...mock.status, state: 'connected', idle_reason: '', uses: ['state'], state_last_s: 3,
      ups_available: true, state_status: 'OL', state_vars: 36 };
  }

  test('turns the discovery on with the default prefix: the POST carries the form', async ({ page }) => {
    stateOn();
    await openMqtt(page);
    await expect(page.locator('#mqtt-ha-on')).not.toBeChecked();
    await expect(page.locator('#mqtt-ha-on')).toBeEnabled();
    await expect(page.locator('#mqtt-ha-prefix')).toHaveValue('homeassistant');
    await expect(page.locator('#mqtt-ha-needs-state')).toBeHidden();
    await expect(page.locator('#mqtt-topic-ha')).toHaveText('homeassistant/sensor/ESP32-S3-A1B2C3/…/config');
    await expect(page.locator('#mqtt-topic-ha-sub')).toHaveText('Home Assistant discovery off');

    await page.locator('#mqtt-ha-row .switch').click();
    await expect(page.locator('#mqtt-ha-on-state')).toHaveText('On');
    mock.status = { ...mock.status, ha_entities: 9 };
    await page.click('#btn-save-mqtt-state');

    await expect(page.locator('#mqtt-state-result')).toContainText('Saved');
    expect(mock.posts).toEqual([{
      mqtt: { publish_state: true, state_interval: 30, ha_discovery: true, ha_prefix: 'homeassistant' },
    }]);
    await expect(page.locator('#mqtt-topic-ha-sub')).toHaveText('9 entities published');
    await expect(page.locator('#mqtt-uses-list')).toContainText('Home Assistant discovery (below)');
  });

  test('needs the UPS state: disabled with the note, enabled once the state is on in the form', async ({ page }) => {
    configured(mock);
    await openMqtt(page);
    await expect(page.locator('#mqtt-ha-on')).toBeDisabled();
    await expect(page.locator('#mqtt-ha-prefix')).toBeDisabled();
    await expect(page.locator('#mqtt-ha-needs-state')).toBeVisible();
    await page.locator('#mqtt-state-row .switch').click();
    await expect(page.locator('#mqtt-ha-on')).toBeEnabled();
    await expect(page.locator('#mqtt-ha-prefix')).toBeEnabled();
    await expect(page.locator('#mqtt-ha-needs-state')).toBeHidden();
  });

  test('the UPS state turned off: the POST leaves the discovery fields to the firmware', async ({ page }) => {
    stateOn();
    mock.mqtt = { ...mock.mqtt, ha_discovery: true, ha_prefix: 'ha' };
    await openMqtt(page);
    await page.locator('#mqtt-state-row .switch').click();
    await expect(page.locator('#mqtt-ha-prefix')).toBeDisabled();
    await page.click('#btn-save-mqtt-state');
    await expect(page.locator('#mqtt-state-result')).toContainText('Saved');
    expect(mock.posts).toEqual([{ mqtt: { publish_state: false, state_interval: 30 } }]);
  });

  test('a new prefix follows in the topic row and in the POST', async ({ page }) => {
    stateOn();
    mock.mqtt = { ...mock.mqtt, ha_discovery: true };
    await openMqtt(page);
    await page.fill('#mqtt-ha-prefix', 'ha/discovery');
    await expect(page.locator('#mqtt-topic-ha')).toHaveText('ha/discovery/sensor/ESP32-S3-A1B2C3/…/config');
    await page.click('#btn-save-mqtt-state');
    await expect(page.locator('#mqtt-state-result')).toContainText('Saved');
    expect(mock.posts[0].mqtt.ha_prefix).toBe('ha/discovery');
    expect(mock.posts[0].mqtt.ha_discovery).toBe(true);
  });

  const long = 'a'.repeat(65);
  for (const bad of ['', 'ha/#', 'a+b', long]) {
    test(`prefix "${bad.length > 10 ? '65 characters' : bad}" is refused in the browser, no POST`, async ({ page }) => {
      stateOn();
      await openMqtt(page);
      // maxlength stops typing at 64: the value is set as a paste past the limit would
      await page.locator('#mqtt-ha-prefix').evaluate((el: HTMLInputElement, v: string) => {
        el.value = v;
        el.dispatchEvent(new Event('input', { bubbles: true }));
      }, bad);
      await page.click('#btn-save-mqtt-state');
      await expect(page.locator('#mqtt-state-error-text')).toHaveText(
        'Discovery prefix must be 1 to 64 characters, without + or #');
      await expect(page.locator('#f-mqtt-ha-prefix')).toHaveClass(/invalid/);
      await expect(page.locator('#mqtt-ha-prefix')).toBeFocused();
      expect(mock.posts).toEqual([]);
    });
  }

  test('a 400 of the firmware is shown on the prefix field', async ({ page }) => {
    stateOn();
    await openMqtt(page);
    mock.postStatus = 400;
    mock.postBody = { error: 'Invalid discovery prefix', field: 'ha_prefix' };
    await page.fill('#mqtt-ha-prefix', 'ha2');
    await page.click('#btn-save-mqtt-state');
    await expect(page.locator('#mqtt-state-error-text')).toHaveText('Invalid discovery prefix');
    await expect(page.locator('#f-mqtt-ha-prefix')).toHaveClass(/invalid/);
    await expect(page.locator('#f-mqtt-state-interval')).not.toHaveClass(/invalid/);
  });

  test('the 10 s refresh leaves switch and prefix as edited', async ({ page }) => {
    await page.clock.install();
    stateOn();
    await openMqtt(page);
    await page.locator('#mqtt-ha-row .switch').click();
    await page.fill('#mqtt-ha-prefix', 'ha3');
    mock.status = { ...mock.status, state_last_s: 13 };
    await page.clock.runFor(10_000);
    await expect(page.locator('#mqtt-state-last')).toHaveText('13 s ago');
    await expect(page.locator('#mqtt-ha-on')).toBeChecked();
    await expect(page.locator('#mqtt-ha-prefix')).toHaveValue('ha3');
  });

  test('usable at 390 px: no horizontal scroll', async ({ page }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    stateOn();
    mock.mqtt = { ...mock.mqtt, ha_discovery: true };
    mock.status = { ...mock.status, uses: ['state', 'discovery'], ha_entities: 11 };
    await openMqtt(page);
    await page.locator('#mqtt-ha-row').scrollIntoViewIfNeeded();
    await expect(page.locator('#mqtt-ha-prefix')).toBeVisible();
    const spill = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
    expect(spill).toBeLessThanOrEqual(0);
  });
});

test.describe('MQTT tab, giving up the Home Assistant entity removal (US-174)', () => {
  let mock: Mock;
  // Requests to POST /api/mqtt/ha-cleanup/abandon, with their content type
  let abandons: { contentType: string; body: string }[];
  let abandonStatus: number;

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    mock = newMock();
    abandons = [];
    abandonStatus = 200;
    await routeMqtt(page, mock);
    await page.route('**/api/mqtt/ha-cleanup/abandon', async route => {
      const req = route.request();
      if (req.method() !== 'POST') return route.fallback();
      abandons.push({ contentType: req.headers()['content-type'] || '', body: req.postData() || '' });
      if (abandonStatus !== 200) return route.fulfill({ status: abandonStatus, json: { error: 'Failed to give up' } });
      // The firmware empties the queue; the log task stops the client unless another use is on
      const uses = mock.status.uses.filter(u => u !== 'discovery');
      mock.status = uses.length > 0
        ? { ...mock.status, uses, ha_cleanup_pending: false }
        : { ...mock.status, uses, ha_cleanup_pending: false, state: 'idle', idle_reason: 'nothing_to_publish', error: '' };
      return route.fulfill({ json: { success: true } });
    });
  });

  // UPS state just turned off with the broker down: the removal keeps the client trying
  function waiting(state: State = 'error', uses: string[] = ['discovery']): void {
    configured(mock);
    mock.mqtt = { ...mock.mqtt, ha_discovery: true };
    mock.status = { ...mock.status, state, idle_reason: '', uses, ha_cleanup_pending: true,
      error: state === 'error' ? 'Broker unreachable' : '' };
  }

  test('gives up the removal: the client stops and the note says what is left', async ({ page }) => {
    waiting();
    await openMqtt(page);
    await expect(page.locator('#mqtt-ha-cleanup')).toBeVisible();
    await expect(page.locator('#mqtt-ha-cleanup')).toContainText('remove the Home Assistant entities');
    await expect(page.locator('#mqtt-ha-abandoned')).toBeHidden();
    await expect(page.locator('#mqtt-uses-list')).toContainText('Home Assistant discovery');

    await page.click('#btn-mqtt-ha-abandon');

    await expect(page.locator('#mqtt-ha-abandoned')).toBeVisible();
    await expect(page.locator('#mqtt-ha-abandoned')).toContainText(
      'stay there until you turn Home Assistant discovery on and off again with the broker reachable');
    await expect(page.locator('#mqtt-ha-cleanup')).toBeHidden();
    expect(abandons).toHaveLength(1);
    expect(abandons[0].contentType).toContain('application/json');
    await expect(page.locator('#mqtt-badge')).toContainText('Idle');
    await expect(page.locator('#mqtt-badge-sub')).toHaveText('nothing to publish');
    await expect(page.locator('#mqtt-uses-list')).toHaveText('none');
    await expect(page.locator('#mqtt-problem')).toBeHidden();
    // The broker settings are not touched
    expect(mock.posts).toEqual([]);
  });

  test('the client takes seconds to stop: the page reads the state again until idle', async ({ page }) => {
    await page.clock.install();
    waiting();
    // Idle at the fourth read after the request: more than the read right after it, the one at
    // 1.5 s and the 10 s refresh would give within the 6.5 s below
    let stopAfterReads = 4;
    await openMqtt(page);
    // Field test: with the broker down the client stops 6-16 s after the request
    await page.unroute('**/api/mqtt/ha-cleanup/abandon');
    await page.route('**/api/mqtt/ha-cleanup/abandon', async route => {
      abandons.push({ contentType: route.request().headers()['content-type'] || '', body: route.request().postData() || '' });
      mock.status = { ...mock.status, uses: [], ha_cleanup_pending: false };
      return route.fulfill({ json: { success: true } });
    });
    await page.route('**/api/mqtt', async route => {
      if (route.request().method() === 'GET' && mock.status.uses.length === 0 && mock.status.state === 'error') {
        if (--stopAfterReads <= 0) mock.status = { ...mock.status, state: 'idle', idle_reason: 'nothing_to_publish', error: '' };
      }
      return route.fallback();
    });
    await page.click('#btn-mqtt-ha-abandon');
    await expect(page.locator('#mqtt-ha-abandoned')).toBeVisible();
    await expect(page.locator('#mqtt-badge')).toContainText('Error');
    const before = mock.answers.length;
    // Well before the 10 s refresh
    await page.clock.runFor(6_500);
    await expect(page.locator('#mqtt-badge')).toContainText('Idle');
    await expect(page.locator('#mqtt-badge-sub')).toHaveText('nothing to publish');
    // Once idle, no more extra reads until the 10 s refresh
    const reads = mock.answers.length;
    expect(reads).toBeGreaterThan(before);
    await page.clock.runFor(3_000);
    expect(mock.answers.length).toBe(reads);
  });

  test('another use keeps the client on after giving up', async ({ page }) => {
    waiting('error', ['log', 'discovery']);
    await openMqtt(page);
    await page.click('#btn-mqtt-ha-abandon');
    await expect(page.locator('#mqtt-ha-abandoned')).toBeVisible();
    await expect(page.locator('#mqtt-ha-cleanup')).toBeHidden();
    await expect(page.locator('#mqtt-uses-list')).toContainText('Logs');
    await expect(page.locator('#mqtt-uses-list')).not.toContainText('Home Assistant discovery');
    await expect(page.locator('#mqtt-badge')).toContainText('Error');
  });

  test('shown while connecting with a removal queued', async ({ page }) => {
    waiting('connecting');
    await openMqtt(page);
    await expect(page.locator('#mqtt-ha-cleanup')).toBeVisible();
  });

  const hidden: { name: string; state: State; pending: boolean }[] = [
    { name: 'connected with a removal queued', state: 'connected', pending: true },
    { name: 'error without a removal', state: 'error', pending: false },
    { name: 'idle', state: 'idle', pending: false },
  ];
  for (const h of hidden) {
    test(`not shown: ${h.name}`, async ({ page }) => {
      waiting(h.state);
      mock.status = { ...mock.status, ha_cleanup_pending: h.pending,
        idle_reason: h.state === 'idle' ? 'nothing_to_publish' : '' };
      await openMqtt(page);
      await expect(page.locator('#mqtt-badge')).toBeVisible();
      await expect(page.locator('#mqtt-ha-cleanup')).toBeHidden();
      await expect(page.locator('#mqtt-ha-abandoned')).toBeHidden();
    });
  }

  test('the warning goes away by itself once the removal reaches the broker', async ({ page }) => {
    await page.clock.install();
    waiting('connecting');
    await openMqtt(page);
    await expect(page.locator('#mqtt-ha-cleanup')).toBeVisible();
    mock.status = { ...mock.status, state: 'connected', ha_cleanup_pending: false };
    await page.clock.runFor(10_000);
    await expect(page.locator('#mqtt-ha-cleanup')).toBeHidden();
    await expect(page.locator('#mqtt-ha-abandoned')).toBeHidden();
  });

  test('a failed request: message, button again, no note', async ({ page }) => {
    waiting();
    abandonStatus = 500;
    await openMqtt(page);
    await page.click('#btn-mqtt-ha-abandon');
    await expect(page.locator('#mqtt-ha-cleanup-result')).toHaveText('Could not give up the removal: Failed to give up');
    await expect(page.locator('#btn-mqtt-ha-abandon')).toBeEnabled();
    await expect(page.locator('#mqtt-ha-cleanup')).toBeVisible();
    await expect(page.locator('#mqtt-ha-abandoned')).toBeHidden();
  });

  test('usable at 390 px: warning and note without horizontal scroll', async ({ page }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    waiting();
    await openMqtt(page);
    const spill = () => page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);
    await page.locator('#mqtt-ha-cleanup').scrollIntoViewIfNeeded();
    await expect(page.locator('#btn-mqtt-ha-abandon')).toBeVisible();
    expect(await spill()).toBeLessThanOrEqual(0);
    await page.click('#btn-mqtt-ha-abandon');
    await expect(page.locator('#mqtt-ha-abandoned')).toBeVisible();
    expect(await spill()).toBeLessThanOrEqual(0);
  });
});
