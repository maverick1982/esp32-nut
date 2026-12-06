import { test, expect, Page, Request } from '@playwright/test';
import { serveIndex } from './support/webui';

// Static IP section of the Network page (US-162, docs/mockups/US-162): shown when
// /api/config has network.static_ip {enabled, ip, mask, gateway, dns1, dns2, paused}
// (WebApiJson::staticIpJson, every board since US-163), saved with POST
// /api/network/static-ip (WebApiJson::checkStaticIpBody). Same rules and messages as
// StaticIp::validate(): the first rule that fails is shown under its field; a 400
// {error, field} goes in the section alert. One configuration for the active link, Wi-Fi or
// Ethernet (US-163); paused: saved but not used by this session (double reset).

const DEFAULT_S3 = 'esp32-nut-56d784';
const DHCP = { enabled: false, ip: '', mask: '', gateway: '', dns1: '', dns2: '' };
const STATIC = {
  enabled: true, ip: '192.168.1.50', mask: '255.255.255.0', gateway: '192.168.1.254', dns1: '1.1.1.1', dns2: '8.8.8.8',
};

const WIFI_UP = {
  type: 'wifi', state: 'connected', ip: '192.168.1.126', gateway: '192.168.1.1',
  mac: '3C:84:27:56:D7:84', dhcp: true, ssid: 'HomeNetwork', rssi: -58,
};
const ETH_UP = {
  type: 'ethernet', state: 'connected', ip: '192.168.1.50', gateway: '192.168.1.1',
  mac: '30:ED:A0:E1:4B:7C', dhcp: true, link_speed: 100, full_duplex: true,
};

const s3Config = (staticIp: object, mode = 'STA') => ({
  wifi: { ssid: 'HomeNetwork', mode },
  network: {
    type: 'wifi', links: ['wifi'], hostname: { name: DEFAULT_S3, custom: '', default: DEFAULT_S3 },
    static_ip: staticIp,
  },
});
const p4Config = (staticIp: object) => ({
  wifi: { ssid: '', mode: 'STA' },
  network: {
    type: 'ethernet', links: ['ethernet'],
    hostname: { name: 'esp32-nut-e14b7c', custom: '', default: 'esp32-nut-e14b7c' },
    static_ip: staticIp,
  },
});
// Saved, but not used by this session (access point or recovery window of the double reset)
const PAUSED = { ...STATIC, paused: true };

type Answer = { status?: number; json: object };
const RESTART = { json: { success: true, restart: true } };
const NO_CHANGE = { json: { success: true, restart: false } };

// Opens the Network page; every POST /api/network/static-ip is recorded and answered with `answer`
async function openNetwork(page: Page, config: object, network: object, answer: Answer) {
  const posts: object[] = [];
  await serveIndex(page);
  await page.route('**/api/config', route => route.fulfill({ json: config }));
  await page.route('**/api/system-status', route =>
    route.fulfill({ json: { wifi: { status: 'x' }, network, ups: { status: 'Eaton 3S' } } }));
  await page.route('**/api/network/static-ip', (route, request: Request) => {
    posts.push(request.postDataJSON());
    return route.fulfill({ status: answer.status ?? 200, json: answer.json });
  });
  await page.goto('http://esp32.local/');
  await page.click('button[data-target="network"]');
  await expect(page.locator('h1.page-title')).toHaveText('Network');
  return posts;
}

const section = (page: Page) => page.locator('.net-section[data-section="static-ip"]');
// The checkbox is hidden behind the slider: the user clicks the switch
const toggleSwitch = (page: Page) => page.locator('label.switch:has(#static-ip-enabled)').click();

async function fillStatic(page: Page, v: Record<string, string>) {
  await page.fill('#static-ip-address', v.ip);
  await page.fill('#static-ip-mask', v.mask);
  await page.fill('#static-ip-gateway', v.gateway);
  await page.fill('#static-ip-dns1', v.dns1);
  await page.fill('#static-ip-dns2', v.dns2);
}

test.describe('Static IP section of the Network page (US-162, US-163)', () => {
  test('switches from DHCP to a static IP and restarts', async ({ page }) => {
    const posts = await openNetwork(page, s3Config(DHCP), WIFI_UP, RESTART);

    await expect(section(page)).toBeVisible();
    await expect(page.locator('#static-ip-mode')).toHaveText('DHCP');
    await expect(page.locator('#static-ip-enabled')).not.toBeChecked();
    await expect(page.locator('#static-ip-state')).toHaveText('Off');
    await expect(page.locator('#static-ip-address')).toBeDisabled();
    await expect(page.locator('#static-ip-note')).toHaveClass(/info/);

    await toggleSwitch(page);
    await expect(page.locator('#static-ip-state')).toHaveText('On');
    await expect(page.locator('#static-ip-address')).toBeEnabled();
    await fillStatic(page, STATIC);
    await page.click('#btn-static-ip');

    await expect(page.locator('#btn-static-ip')).toHaveText(/Saved/);
    await expect(page.locator('#btn-static-ip')).toBeDisabled();
    await expect(page.locator('#static-ip-address')).toBeDisabled();
    await expect(page.locator('#static-ip-success')).toBeVisible();
    await expect(page.locator('#static-ip-success-text')).toContainText('http://192.168.1.50');
    await expect(page.locator('#static-ip-countdown')).toBeVisible();
    await expect(page.locator('#lbl-wifi')).toHaveText('Wi-Fi: Restarting...');
    expect(posts).toEqual([STATIC]);
  });

  test('invalid values are shown under their field and nothing is sent', async ({ page }) => {
    const posts = await openNetwork(page, s3Config(DHCP), WIFI_UP, RESTART);
    await toggleSwitch(page);

    const cases: Array<[Record<string, string>, string, string]> = [
      [{ ...STATIC, ip: '192.168.2.50' }, 'address', 'The IP address must be in the same subnet as the gateway'],
      [{ ...STATIC, mask: '255.0.255.0' }, 'mask',
        'Invalid subnet mask: use a contiguous mask from /1 (128.0.0.0) to /30 (255.255.255.252)'],
      [{ ...STATIC, ip: '192.168.1.255' }, 'address', 'The IP address cannot be the broadcast address'],
      [{ ...STATIC, ip: '192.168.1.0' }, 'address', 'The IP address cannot be the network address'],
      [{ ...STATIC, ip: '192.168.1.254' }, 'address', 'The IP address cannot be the same as the gateway'],
      [{ ...STATIC, ip: '192.168.01.50' }, 'address', 'Invalid IP address'],
      [{ ...STATIC, gateway: '' }, 'gateway', 'Invalid gateway'],
      [{ ...STATIC, dns1: '' }, 'dns1', 'Invalid primary DNS server'],
      [{ ...STATIC, dns2: '224.0.0.1' }, 'dns2', 'Invalid secondary DNS server'],
    ];
    for (const [values, field, message] of cases) {
      await fillStatic(page, values);
      await page.click('#btn-static-ip');
      await expect(page.locator(`#err-static-ip-${field}`)).toBeVisible();
      await expect(page.locator(`#err-static-ip-${field}`)).toHaveText(message);
      await expect(page.locator(`#static-ip-${field}`)).toHaveClass(/invalid/);
      await expect(page.locator('#static-ip-error')).toBeHidden();
    }
    // The secondary DNS is optional
    await fillStatic(page, { ...STATIC, dns2: '' });
    await expect(page.locator('.static-ip-form .field-error:visible')).toHaveCount(0);
    expect(posts).toEqual([]);
  });

  test('an error from the API is shown in the alert and the form can be used again', async ({ page }) => {
    const posts = await openNetwork(page, s3Config(DHCP), WIFI_UP,
      { status: 400, json: { error: 'Invalid gateway', field: 'gateway' } });
    await toggleSwitch(page);
    await fillStatic(page, STATIC);
    await page.click('#btn-static-ip');

    await expect(page.locator('#static-ip-error')).toBeVisible();
    await expect(page.locator('#static-ip-error-text')).toHaveText('Invalid gateway');
    await expect(page.locator('#static-ip-gateway')).toHaveClass(/invalid/);
    await expect(page.locator('#btn-static-ip')).toBeEnabled();
    await expect(page.locator('#static-ip-address')).toBeEnabled();
    expect(posts.length).toBe(1);

    await page.fill('#static-ip-gateway', '192.168.1.1');
    await expect(page.locator('#static-ip-error')).toBeHidden();
  });

  test('saved values fill the form; turning the switch off goes back to DHCP', async ({ page }) => {
    const posts = await openNetwork(page, s3Config(STATIC), { ...WIFI_UP, ip: '192.168.1.50', dhcp: false }, RESTART);

    await expect(page.locator('#static-ip-mode')).toHaveText('Static');
    await expect(page.locator('#static-ip-enabled')).toBeChecked();
    await expect(page.locator('#static-ip-address')).toHaveValue('192.168.1.50');
    await expect(page.locator('#static-ip-mask')).toHaveValue('255.255.255.0');
    await expect(page.locator('#static-ip-gateway')).toHaveValue('192.168.1.254');
    await expect(page.locator('#static-ip-dns1')).toHaveValue('1.1.1.1');
    await expect(page.locator('#static-ip-dns2')).toHaveValue('8.8.8.8');
    // The Wi-Fi section says the address does not come from DHCP
    await expect(page.locator('.net-section[data-section="wifi"] [data-net-field="dhcp"]')).toHaveText('Off');

    await toggleSwitch(page);
    await expect(page.locator('#static-ip-address')).toBeDisabled();
    await expect(page.locator('#static-ip-address')).toHaveValue('192.168.1.50');
    await page.click('#btn-static-ip');

    await expect(page.locator('#static-ip-success')).toBeVisible();
    await expect(page.locator('#static-ip-success-text')).toContainText('DHCP');
    expect(posts).toEqual([{ enabled: false }]);
  });

  test('saving the same values changes nothing', async ({ page }) => {
    const posts = await openNetwork(page, s3Config(STATIC), WIFI_UP, NO_CHANGE);
    await page.click('#btn-static-ip');
    await expect(page.locator('#btn-static-ip')).toHaveText('No changes');
    await expect(page.locator('#static-ip-success')).toBeHidden();
    expect(posts).toEqual([STATIC]);
  });

  test('after the restart the page opens the new address', async ({ page }) => {
    await page.clock.install();
    const opened: string[] = [];
    await page.route('http://192.168.1.50/**', route => {
      opened.push(route.request().url());
      return route.fulfill({ status: 200, contentType: 'text/html', body: '<html><body>new address</body></html>' });
    });
    await openNetwork(page, s3Config(DHCP), WIFI_UP, RESTART);
    await toggleSwitch(page);
    await fillStatic(page, STATIC);
    await page.click('#btn-static-ip');
    await expect(page.locator('#static-ip-success')).toBeVisible();

    await page.clock.runFor(16000);
    await expect.poll(() => opened).toContain('http://192.168.1.50/');
  });

  test('in the access point session the note says the static IP is paused', async ({ page }) => {
    await openNetwork(page, s3Config(PAUSED, 'AP'), WIFI_UP, RESTART);
    await expect(page.locator('#static-ip-note')).toHaveClass(/warning/);
    await expect(page.locator('#static-ip-note-text')).toContainText('Static IP paused for this session');
  });

  test('on Ethernet the note says the same configuration applies to the active connection', async ({ page }) => {
    // A board with Wi-Fi on its W5500 (US-163): the static IP is in use there too
    await openNetwork(page, s3Config(STATIC), { ...ETH_UP, dhcp: false }, RESTART);
    await expect(page.locator('#static-ip-note')).toHaveClass(/info/);
    await expect(page.locator('#static-ip-note-text')).toContainText('active connection');
    await expect(page.locator('#static-ip-help')).toContainText('access point');
  });

  test('a board without Wi-Fi switches its Ethernet link to a static IP', async ({ page }) => {
    const posts = await openNetwork(page, p4Config(DHCP), ETH_UP, RESTART);

    await expect(section(page)).toBeVisible();
    await expect(page.locator('#static-ip-mode')).toHaveText('DHCP');
    await expect(page.locator('#static-ip-note')).toHaveClass(/info/);
    await expect(page.locator('#static-ip-note-text')).toContainText('Ethernet connection');
    await expect(page.locator('#static-ip-help')).toContainText('recovery window');
    await expect(page.locator('#static-ip-help')).not.toContainText('access point');

    await toggleSwitch(page);
    await fillStatic(page, STATIC);
    await page.click('#btn-static-ip');

    await expect(page.locator('#static-ip-success')).toBeVisible();
    await expect(page.locator('#static-ip-success-text')).toContainText('http://192.168.1.50');
    await expect(page.locator('#static-ip-countdown')).toBeVisible();
    expect(posts).toEqual([STATIC]);
  });

  test('after the double reset a board without Wi-Fi shows the static IP as paused', async ({ page }) => {
    // Session with the recovery window (US-091): DHCP, the saved values stay until changed
    const posts = await openNetwork(page, p4Config(PAUSED), ETH_UP, RESTART);

    await expect(page.locator('#static-ip-note')).toHaveClass(/warning/);
    await expect(page.locator('#static-ip-note-text')).toContainText('Static IP paused for this session');
    await expect(page.locator('#static-ip-address')).toHaveValue('192.168.1.50');

    await toggleSwitch(page);
    await page.click('#btn-static-ip');
    await expect(page.locator('#static-ip-success')).toBeVisible();
    expect(posts).toEqual([{ enabled: false }]);
  });
});
