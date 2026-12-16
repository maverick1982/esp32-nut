import { test, expect, Page } from '@playwright/test';
import { serveIndex, serveLogin, serveUpdatePage } from './support/webui';

// US-061 — Web UI authentication: /login page (first setup and sign in), session
// expired while the main UI is open, logout from the sidebar, OTA upload without
// a session. US-062 — "Remember me", wait after too many attempts (429) and
// "Log out of all devices". Serves the real data/www sources (support/webui.ts) and mocks the
// auth API with page.route.

const HOME = 'http://esp32.local/';
const LOGIN = 'http://esp32.local/login';

const USER = 'admin';
const GOOD_PASSWORD = 'correct-horse';

interface AuthMock {
  configured: boolean;
  authenticated: boolean;
  apMode: boolean;
  /** /api/ups-vars answers 401 once this is true */
  expired: boolean;
  statusHits: number;
  upsVarsHits: number;
  /** polling requests (/api/ups-vars, /api/system-status) after the first 401 */
  pollsAfterExpiry: number;
  loginPosts: { contentType?: string; body: unknown }[];
  credentialPosts: { contentType?: string; body: unknown }[];
  logoutPosts: number;
  logoutAllPosts: { contentType?: string; body: string | null }[];
  /** when set, every login answers 429 with this body and headers */
  throttle: { body: Record<string, unknown>; headers?: Record<string, string> } | null;
  /** when set, logout-all answers 500 storage_error and the session stays open */
  logoutAllFails: boolean;
  /** when set, the credentials POST finds them created meanwhile by another browser and answers this */
  createRace: { status: number; json: Record<string, unknown> } | null;
  /** US-091: recovery window open (board without Wi-Fi after a double reset) */
  recovery: boolean;
  recoveryRemainingS: number;
  /** US-149: recovery_method in the status ("access_point" / "recovery_window"), omitted when undefined */
  recoveryMethod?: string;
  /** US-149: the status answers 500 */
  statusFails: boolean;
  /** US-173: ap_ssid in the status, omitted when undefined */
  apSsid?: string;
}

function defaultMock(): AuthMock {
  return {
    configured: true,
    authenticated: false,
    apMode: false,
    expired: false,
    statusHits: 0,
    upsVarsHits: 0,
    pollsAfterExpiry: 0,
    loginPosts: [],
    credentialPosts: [],
    logoutPosts: 0,
    logoutAllPosts: [],
    throttle: null,
    logoutAllFails: false,
    createRace: null,
    recovery: false,
    recoveryRemainingS: 0,
    recoveryMethod: undefined,
    statusFails: false,
    apSsid: undefined,
  };
}

let mock: AuthMock;

// Registered after serveIndex/serveLogin, so these take precedence over the
// API catch-all of support/webui.ts.
async function mockApi(page: Page) {
  await page.route('**/api/auth/status', route => {
    mock.statusHits++;
    if (mock.statusFails) {
      return route.fulfill({ status: 500, json: { error: 'internal' } });
    }
    const body: Record<string, unknown> = {
      configured: mock.configured,
      authenticated: mock.authenticated,
      ap_mode: mock.apMode,
    };
    if (mock.recoveryMethod !== undefined) body.recovery_method = mock.recoveryMethod;
    if (mock.apSsid !== undefined) body.ap_ssid = mock.apSsid;
    if (mock.authenticated) body.username = USER;
    if (mock.recovery) {
      body.recovery = true;
      body.recovery_remaining_s = mock.recoveryRemainingS;
    }
    return route.fulfill({ json: body });
  });

  await page.route('**/api/auth/login', route => {
    const req = route.request();
    if (req.method() !== 'POST') return route.fallback();
    const body = req.postDataJSON() as { username?: string; password?: string };
    mock.loginPosts.push({ contentType: req.headers()['content-type'], body });
    if (mock.throttle) {
      return route.fulfill({ status: 429, json: mock.throttle.body, headers: mock.throttle.headers });
    }
    if (!mock.configured) {
      return route.fulfill({ status: 409, json: { error: 'setup_required' } });
    }
    if (body.username === USER && body.password === GOOD_PASSWORD) {
      mock.authenticated = true;
      return route.fulfill({ json: { success: true, username: USER } });
    }
    return route.fulfill({ status: 401, json: { error: 'invalid_credentials' } });
  });

  await page.route('**/api/auth/credentials', route => {
    const req = route.request();
    if (req.method() !== 'POST') return route.fallback();
    mock.credentialPosts.push({ contentType: req.headers()['content-type'], body: req.postDataJSON() });
    if (mock.createRace) {
      mock.configured = true;
      return route.fulfill({ status: mock.createRace.status, json: mock.createRace.json });
    }
    if (mock.recovery) {
      // US-091: the firmware replaces the credentials, closes every session and signs the creator in
      mock.recovery = false;
      mock.authenticated = true;
      return route.fulfill({ json: { success: true, username: USER, sessions_closed: true } });
    }
    if (mock.configured) {
      return route.fulfill({ status: 409, json: { error: 'already_configured' } });
    }
    mock.configured = true;
    mock.authenticated = true;
    return route.fulfill({ json: { success: true, username: USER } });
  });

  await page.route('**/api/auth/logout', route => {
    if (route.request().method() !== 'POST') return route.fallback();
    mock.logoutPosts++;
    mock.authenticated = false;
    return route.fulfill({ json: { success: true } });
  });

  await page.route('**/api/auth/logout-all', route => {
    const req = route.request();
    if (req.method() !== 'POST') return route.fallback();
    mock.logoutAllPosts.push({ contentType: req.headers()['content-type'], body: req.postData() });
    if (mock.logoutAllFails) {
      return route.fulfill({ status: 500, json: { error: 'storage_error' } });
    }
    mock.authenticated = false;
    return route.fulfill({ json: { success: true } });
  });

  await page.route('**/api/ups-vars', route => {
    mock.upsVarsHits++;
    if (mock.expired) {
      mock.pollsAfterExpiry++;
      return route.fulfill({ status: 401, json: { error: 'unauthorized' } });
    }
    return route.fulfill({ json: { 'ups.status': 'OL', 'battery.charge': '100', 'ups.load': '15' } });
  });

  await page.route('**/api/system-status', route => {
    if (mock.expired) {
      mock.pollsAfterExpiry++;
      return route.fulfill({ status: 401, json: { error: 'unauthorized' } });
    }
    return route.fulfill({
      json: { wifi: { status: 'Connected', ssid: 'lab', ip: '192.168.1.50' }, ups: { status: 'Connected' } },
    });
  });
}

test.describe('Web UI authentication (US-061)', () => {
  test.beforeEach(async ({ page }) => {
    mock = defaultMock();
    // Both pages: the flows redirect from /login to / and back
    await serveIndex(page);
    await serveLogin(page);
    await mockApi(page);
  });

  test('first setup: client-side validation, then credentials created and redirect to /', async ({ page }) => {
    mock.configured = false;
    await page.goto(LOGIN);

    await expect(page.locator('#view-create')).toBeVisible();
    await expect(page.locator('#view-create h2')).toHaveText('Create credentials');
    await expect(page.locator('#view-signin')).toBeHidden();

    // Password and confirmation differ
    await page.locator('#new-username').fill(USER);
    await page.locator('#new-password').fill(GOOD_PASSWORD);
    await page.locator('#new-password2').fill('another-horse');
    await page.locator('#btn-create').click();
    await expect(page.locator('#err-password2')).toBeVisible();
    await expect(page.locator('#err-password2')).toHaveText('Passwords do not match');
    await expect(page.locator('#create-error')).toBeVisible();

    // Password of 7 characters
    await page.locator('#new-password').fill('short12');
    await page.locator('#new-password2').fill('short12');
    await page.locator('#btn-create').click();
    await expect(page.locator('#err-password')).toBeVisible();
    await expect(page.locator('#err-password')).toHaveText('Password is too short (minimum 8 characters)');
    await expect(page.locator('#create-error')).toBeVisible();
    await expect(page).toHaveURL(LOGIN);
    expect(mock.credentialPosts).toHaveLength(0);

    // Valid data
    await page.locator('#new-password').fill(GOOD_PASSWORD);
    await page.locator('#new-password2').fill(GOOD_PASSWORD);
    await expect(page.locator('#err-password')).toBeHidden();
    await expect(page.locator('#err-password2')).toBeHidden();
    await page.locator('#btn-create').click();

    await expect(page).toHaveURL(HOME);
    expect(mock.credentialPosts).toEqual([
      { contentType: 'application/json', body: { username: USER, password: GOOD_PASSWORD } },
    ]);
  });

  // Credentials created meanwhile by another browser: in STA the firmware now
  // treats the POST as a change without a session (401 unauthorized, US-063);
  // 409 already_configured is the internal creation path
  for (const race of [
    { status: 401, json: { error: 'unauthorized' } },
    { status: 409, json: { error: 'already_configured' } },
  ]) {
    test(`first setup race: ${race.status} ${race.json.error} goes back to Sign in with a message`, async ({ page }) => {
      mock.configured = false;
      await page.goto(LOGIN);
      await expect(page.locator('#view-create')).toBeVisible();

      mock.createRace = race;
      await page.locator('#new-username').fill(USER);
      await page.locator('#new-password').fill(GOOD_PASSWORD);
      await page.locator('#new-password2').fill(GOOD_PASSWORD);
      await page.locator('#btn-create').click();

      await expect(page.locator('#view-signin')).toBeVisible();
      await expect(page.locator('#view-create')).toBeHidden();
      await expect(page.locator('#signin-error-text')).toHaveText(
        'Credentials have already been created. Please sign in.');
      await expect(page).toHaveURL(LOGIN);
      expect(mock.credentialPosts).toHaveLength(1);
    });
  }

  test('sign in: wrong credentials show an error and stay, right ones redirect to /', async ({ page }) => {
    await page.goto(LOGIN);

    await expect(page.locator('#view-signin')).toBeVisible();
    await expect(page.locator('#view-create')).toBeHidden();
    await expect(page.locator('#signin-expired')).toBeHidden();

    await page.locator('#login-username').fill(USER);
    await page.locator('#login-password').fill('wrong-password');
    await page.locator('#btn-signin').click();

    await expect(page.locator('#signin-error')).toBeVisible();
    await expect(page.locator('#signin-error-text')).toHaveText('Invalid username or password');
    await expect(page.locator('#login-password')).toHaveValue('');
    await expect(page).toHaveURL(LOGIN);
    expect(mock.loginPosts).toHaveLength(1);

    await page.locator('#login-password').fill(GOOD_PASSWORD);
    await page.locator('#btn-signin').click();

    await expect(page).toHaveURL(HOME);
    expect(mock.loginPosts).toEqual([
      { contentType: 'application/json', body: { username: USER, password: 'wrong-password', remember: false } },
      { contentType: 'application/json', body: { username: USER, password: GOOD_PASSWORD, remember: false } },
    ]);
  });

  test('expired session: a 401 from the polling goes to /login?expired=1 and stops the polling', async ({ page }) => {
    mock.authenticated = true;
    await page.goto(HOME);

    // Main UI open and polling
    await expect(page.locator('#content-ups')).toHaveClass(/active/);
    await expect.poll(() => mock.upsVarsHits).toBeGreaterThanOrEqual(1);

    // The session expires: the next poll gets 401
    mock.authenticated = false;
    mock.expired = true;

    await expect(page).toHaveURL(`${LOGIN}?expired=1`);
    await expect(page.locator('#signin-expired')).toBeVisible();
    await expect(page.locator('#signin-expired')).toContainText('Your session has expired');
    await expect(page.locator('#view-signin')).toBeVisible();

    // Only the request that triggered the redirect reached the device. The
    // check holds for 3.5 s, longer than both polling periods (2 s ups-vars,
    // 3 s system-status): any further request would make it fail.
    const afterRedirect = mock.pollsAfterExpiry;
    expect(afterRedirect).toBeGreaterThanOrEqual(1);
    const since = Date.now();
    await expect.poll(
      () => ({ polls: mock.pollsAfterExpiry, waited: Date.now() - since >= 3500 }),
      { timeout: 6000, intervals: [250] },
    ).toEqual({ polls: afterRedirect, waited: true });
  });

  test('logout: the sidebar button posts /api/auth/logout and goes to /login', async ({ page }) => {
    mock.authenticated = true;
    await page.goto(HOME);

    await expect(page.locator('#sidebar-session')).toBeVisible();
    await expect(page.locator('#session-username')).toHaveText(USER);
    await expect(page.locator('#btn-logout')).toBeVisible();

    await page.locator('#btn-logout').click();

    await expect(page).toHaveURL(LOGIN);
    expect(mock.logoutPosts).toBe(1);
    await expect(page.locator('#view-signin')).toBeVisible();
    await expect(page.locator('#signin-expired')).toBeHidden();
  });

  test('AP mode: the logout button is not shown', async ({ page }) => {
    mock.apMode = true;
    mock.authenticated = true;
    await page.goto(HOME);

    // The status has been answered and the UI has kept polling for 2 s since:
    // the handler of /api/auth/status has long run
    await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);
    await expect.poll(() => mock.upsVarsHits, { timeout: 10000 }).toBeGreaterThanOrEqual(2);

    await expect(page.locator('#sidebar-session')).toBeHidden();
    await expect(page.locator('#btn-logout')).toBeHidden();
    await expect(page.locator('#btn-logout-all')).toBeHidden();
  });

  test('remember me: the checkbox is sent as remember: true and the login goes to /', async ({ page }) => {
    await page.goto(LOGIN);

    const remember = page.locator('#login-remember');
    await expect(remember).toBeVisible();
    await expect(remember).not.toBeChecked();

    await page.locator('#login-username').fill(USER);
    await page.locator('#login-password').fill(GOOD_PASSWORD);
    await remember.check();
    await page.locator('#btn-signin').click();

    await expect(page).toHaveURL(HOME);
    expect(mock.loginPosts).toEqual([
      { contentType: 'application/json', body: { username: USER, password: GOOD_PASSWORD, remember: true } },
    ]);
  });

  test('too many attempts: 429 shows the wait, counts down and then re-enables "Sign in"', async ({ page }) => {
    mock.throttle = { body: { error: 'too_many_attempts', retry_after: 3 } };
    await page.goto(LOGIN);

    const btn = page.locator('#btn-signin');
    const error = page.locator('#signin-error');
    const errorText = page.locator('#signin-error-text');

    await expect(page.locator('#view-signin')).toBeVisible();

    // Each countdown step lasts 1 s, shorter than the slowest expect polling
    // interval: record every change of the alert and the button in the page,
    // so no step can be missed under load.
    await page.evaluate(() => {
      const w = window as unknown as { __throttleSteps: { text: string; shown: boolean; disabled: boolean }[] };
      const text = document.getElementById('signin-error-text')!;
      const alert = document.getElementById('signin-error')!;
      const button = document.getElementById('btn-signin') as HTMLButtonElement;
      w.__throttleSteps = [];
      const snap = () => w.__throttleSteps.push({
        text: text.textContent ?? '', shown: !alert.hidden, disabled: button.disabled,
      });
      new MutationObserver(snap).observe(document.getElementById('signin-form')!, {
        subtree: true, childList: true, characterData: true, attributes: true,
      });
    });

    await page.locator('#login-username').fill(USER);
    await page.locator('#login-password').fill('wrong-password');
    await btn.click();

    await expect(errorText).toContainText('Too many attempts. Try again in');
    await expect(page.locator('#login-password')).toHaveValue('');

    // At zero the message goes away and the button comes back
    await expect(btn).toBeEnabled({ timeout: 6000 });
    await expect(error).toBeHidden();

    // The countdown went 3, 2, 1 s, one step per second, with the button
    // disabled for as long as the alert was shown
    const steps = await page.evaluate(() =>
      (window as unknown as { __throttleSteps: { text: string; shown: boolean; disabled: boolean }[] }).__throttleSteps);
    const shown = steps.filter(st => st.shown && st.text.startsWith('Too many attempts'));
    expect([...new Set(shown.map(st => st.text))]).toEqual([
      'Too many attempts. Try again in 3 s',
      'Too many attempts. Try again in 2 s',
      'Too many attempts. Try again in 1 s',
    ]);
    expect(shown.every(st => st.disabled)).toBe(true);
    expect(mock.loginPosts).toHaveLength(1);
    await expect(page).toHaveURL(LOGIN);
  });

  test('too many attempts: without retry_after in the body the wait comes from Retry-After', async ({ page }) => {
    mock.throttle = { body: { error: 'too_many_attempts' }, headers: { 'Retry-After': '2' } };
    await page.goto(LOGIN);

    await page.locator('#login-username').fill(USER);
    await page.locator('#login-password').fill('wrong-password');
    await page.locator('#btn-signin').click();

    await expect(page.locator('#signin-error-text')).toHaveText('Too many attempts. Try again in 2 s');
    await expect(page.locator('#btn-signin')).toBeDisabled();
    await expect(page.locator('#btn-signin')).toBeEnabled({ timeout: 4000 });
  });

  test('log out of all devices: posts /api/auth/logout-all once and goes to /login', async ({ page }) => {
    mock.authenticated = true;
    await page.goto(HOME);

    await expect(page.locator('#sidebar-session')).toBeVisible();
    const btn = page.locator('#btn-logout-all');
    await expect(btn).toBeVisible();
    await expect(btn).toContainText('Log out of all devices');

    await btn.click();

    await expect(page).toHaveURL(LOGIN);
    expect(mock.logoutAllPosts).toEqual([{ contentType: 'application/json', body: '{}' }]);
    expect(mock.logoutPosts).toBe(0);
    await expect(page.locator('#view-signin')).toBeVisible();
  });

  test('log out of all devices: a 500 shows an error, stays on the page and re-enables the buttons', async ({ page }) => {
    mock.authenticated = true;
    mock.logoutAllFails = true;
    await page.goto(HOME);

    const error = page.locator('#logout-all-error');
    await expect(page.locator('#sidebar-session')).toBeVisible();
    await expect(error).toBeHidden();

    await page.locator('#btn-logout-all').click();

    await expect(error).toBeVisible();
    await expect(error).toHaveText('Could not log out the other devices. Please try again.');
    await expect(page.locator('#btn-logout-all')).toBeEnabled();
    await expect(page.locator('#btn-logout')).toBeEnabled();
    await expect(page).toHaveURL(HOME);
    expect(mock.logoutAllPosts).toHaveLength(1);
    expect(mock.logoutPosts).toBe(0);

    // Retry: the server succeeds this time
    mock.logoutAllFails = false;
    await page.locator('#btn-logout-all').click();
    await expect(page).toHaveURL(LOGIN);
    expect(mock.logoutAllPosts).toHaveLength(2);
  });
});

test.describe('OTA upload without a session (US-061)', () => {
  test('a 401 from POST /update goes to /login', async ({ page }) => {
    mock = defaultMock();
    await serveLogin(page);
    await serveUpdatePage(page);
    await mockApi(page);

    let uploads = 0;
    await page.route('http://esp32.local/update', route => {
      if (route.request().method() !== 'POST') return route.fallback();
      uploads++;
      return route.fulfill({ status: 401, json: { error: 'unauthorized' } });
    });

    await page.goto('http://esp32.local/update');
    await expect(page.locator('#fileInput')).toBeAttached();

    await page.locator('#fileInput').setInputFiles({
      name: 'firmware.bin',
      mimeType: 'application/octet-stream',
      buffer: Buffer.from([0xE9, 0x01, 0x02, 0x03]),
    });

    await expect(page).toHaveURL(LOGIN);
    expect(uploads).toBe(1);
    await expect(page.locator('#view-signin')).toBeVisible();
  });
});

test.describe('Recovery window on boards without Wi-Fi (US-091)', () => {
  test.beforeEach(async ({ page }) => {
    mock = defaultMock();
    await serveIndex(page);
    await serveLogin(page);
    await mockApi(page);
  });

  test('replaces the credentials without the current password and signs in', async ({ page }) => {
    mock.recovery = true;
    mock.recoveryRemainingS = 540;
    await page.goto(LOGIN);

    await expect(page.locator('#view-create')).toBeVisible();
    await expect(page.locator('#view-signin')).toBeHidden();
    await expect(page.locator('#create-title')).toHaveText('Reset credentials');
    await expect(page.locator('#create-badge')).toHaveText('Recovery');
    await expect(page.locator('#create-lead')).toContainText('closes in 9 min');
    await expect(page.locator('#btn-create .btn-label')).toHaveText('Replace and sign in');
    await expect(page.locator('#recovery-signin')).toBeVisible();

    await page.locator('#new-username').fill(USER);
    await page.locator('#new-password').fill(GOOD_PASSWORD);
    await page.locator('#new-password2').fill(GOOD_PASSWORD);
    await page.locator('#btn-create').click();

    await expect(page).toHaveURL(HOME);
    expect(mock.credentialPosts).toHaveLength(1);
    const body = mock.credentialPosts[0].body as Record<string, unknown>;
    expect(body).toEqual({ username: USER, password: GOOD_PASSWORD });
    expect(body).not.toHaveProperty('current_password');
  });

  test('the current credentials still sign in during the window', async ({ page }) => {
    mock.recovery = true;
    mock.recoveryRemainingS = 600;
    await page.goto(LOGIN);

    await expect(page.locator('#view-create')).toBeVisible();
    await page.locator('#link-signin').click();
    await expect(page.locator('#view-signin')).toBeVisible();
    await expect(page.locator('#view-create')).toBeHidden();

    await page.locator('#login-username').fill(USER);
    await page.locator('#login-password').fill(GOOD_PASSWORD);
    await page.locator('#btn-signin').click();
    await expect(page).toHaveURL(HOME);
    expect(mock.credentialPosts).toHaveLength(0);
  });

  test('without the window the login page is unchanged', async ({ page }) => {
    await page.goto(LOGIN);
    await expect(page.locator('#view-signin')).toBeVisible();
    await expect(page.locator('#view-create')).toBeHidden();
    await expect(page.locator('#create-title')).toHaveText('Create credentials');
    await expect(page.locator('#create-badge')).toHaveText('First use');
    await expect(page.locator('#recovery-signin')).toBeHidden();
  });
});

test.describe('Forgot your password (US-149)', () => {
  test.beforeEach(async ({ page }) => {
    mock = defaultMock();
    await serveIndex(page);
    await serveLogin(page);
    await mockApi(page);
  });

  test('boards with Wi-Fi: the link opens and closes the access point steps on the page', async ({ page }) => {
    mock.recoveryMethod = 'access_point';
    await page.goto(LOGIN);
    await expect(page.locator('#view-signin')).toBeVisible();
    await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);

    const link = page.locator('#link-forgot');
    const panel = page.locator('#forgot-panel');
    await expect(link).toBeVisible();
    await expect(link).toHaveText('Forgot your password?');
    await expect(link).toHaveAttribute('aria-expanded', 'false');
    await expect(panel).toBeHidden();

    await link.click();
    await expect(panel).toBeVisible();
    await expect(link).toHaveAttribute('aria-expanded', 'true');
    const wifi = page.locator('#forgot-wifi');
    await expect(wifi).toBeVisible();
    await expect(wifi).toContainText('twice within 3 seconds');
    // No ap_ssid in the status: the pattern of the name (US-173)
    await expect(wifi).toContainText('ESP32-NUT-xxxxxx');
    await expect(wifi).toContainText('12345678');
    await expect(wifi).toContainText('Web Login');
    await expect(wifi).toContainText('Reset credentials');
    await expect(wifi).toContainText('NUT clients cannot reach the board');
    await expect(wifi).toContainText('10 minutes after the last device leaves');
    await expect(page.locator('#forgot-nowifi')).toBeHidden();
    // One procedure: no titles
    await expect(page.locator('.forgot-title')).toHaveCount(2);
    await expect(page.locator('.forgot-title').first()).toBeHidden();
    await expect(page.locator('.forgot-title').last()).toBeHidden();

    await link.click();
    await expect(panel).toBeHidden();
    await expect(link).toHaveAttribute('aria-expanded', 'false');
    await expect(page).toHaveURL(LOGIN);
  });

  test('boards without Wi-Fi: the recovery window steps', async ({ page }) => {
    mock.recoveryMethod = 'recovery_window';
    await page.goto(LOGIN);
    await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);

    await page.locator('#link-forgot').click();
    const noWifi = page.locator('#forgot-nowifi');
    await expect(noWifi).toBeVisible();
    await expect(noWifi).toContainText('twice within 3 seconds');
    await expect(noWifi).toContainText('10 minutes');
    await expect(noWifi).toContainText('without the current password');
    await expect(noWifi).toContainText('current credentials keep working');
    await expect(page.locator('#forgot-wifi')).toBeHidden();
    await expect(page.locator('.forgot-title').last()).toBeHidden();
    await expect(page).toHaveURL(LOGIN);
  });

  for (const c of [
    { name: 'no recovery_method in the status', fails: false },
    { name: 'status request failed', fails: true },
  ]) {
    test(`no status (${c.name}): both procedures with their titles`, async ({ page }) => {
      mock.statusFails = c.fails;
      await page.goto(LOGIN);
      await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);
      await expect(page.locator('#view-signin')).toBeVisible();

      await page.locator('#link-forgot').click();
      await expect(page.locator('#forgot-wifi')).toBeVisible();
      await expect(page.locator('#forgot-nowifi')).toBeVisible();
      await expect(page.locator('.forgot-title').first()).toHaveText('Boards with Wi-Fi (ESP32-S3, Nano ESP32)');
      await expect(page.locator('.forgot-title').last()).toHaveText('Boards without Wi-Fi (ESP32-P4)');
      await expect(page.locator('.forgot-title').first()).toBeVisible();
      await expect(page.locator('.forgot-title').last()).toBeVisible();
    });
  }

  test('the link is not offered on first use', async ({ page }) => {
    mock.configured = false;
    mock.recoveryMethod = 'access_point';
    await page.goto(LOGIN);
    await expect(page.locator('#view-create')).toBeVisible();
    await expect(page.locator('#create-title')).toHaveText('Create credentials');
    await expect(page.locator('#link-forgot')).toBeHidden();
    await expect(page.locator('#forgot-panel')).toBeHidden();
  });

  test('the link is not offered during the recovery window, not even on Sign in', async ({ page }) => {
    mock.recovery = true;
    mock.recoveryRemainingS = 600;
    mock.recoveryMethod = 'recovery_window';
    await page.goto(LOGIN);
    await expect(page.locator('#create-title')).toHaveText('Reset credentials');
    await expect(page.locator('#link-forgot')).toBeHidden();

    await page.locator('#link-signin').click();
    await expect(page.locator('#view-signin')).toBeVisible();
    await expect(page.locator('#forgot-row')).toBeHidden();
    await expect(page.locator('#link-forgot')).toBeHidden();
    await expect(page.locator('#forgot-panel')).toBeHidden();
  });
});

test.describe('Access point name (US-173)', () => {
  test.beforeEach(async ({ page }) => {
    mock = defaultMock();
    await serveIndex(page);
    await serveLogin(page);
    await mockApi(page);
  });

  test('the steps show the exact name of the access point', async ({ page }) => {
    mock.recoveryMethod = 'access_point';
    mock.apSsid = 'ESP32-NUT-D2F3B4';
    await page.goto(LOGIN);
    await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);

    await page.locator('#link-forgot').click();
    await expect(page.locator('#forgot-ap-ssid')).toHaveText('ESP32-NUT-D2F3B4');
    await expect(page.locator('#forgot-wifi')).toContainText('12345678');
    await expect(page.locator('#forgot-ap-hint')).toBeHidden();
  });

  for (const c of [
    { name: 'no ap_ssid in the status', fails: false },
    { name: 'status request failed', fails: true },
  ]) {
    test(`without the name (${c.name}): the pattern and where to find the 6 characters`, async ({ page }) => {
      mock.recoveryMethod = 'access_point';
      mock.statusFails = c.fails;
      await page.goto(LOGIN);
      await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);

      await page.locator('#link-forgot').click();
      await expect(page.locator('#forgot-ap-ssid')).toHaveText('ESP32-NUT-xxxxxx');
      const hint = page.locator('#forgot-ap-hint');
      await expect(hint).toBeVisible();
      await expect(hint).toContainText('esp32-nut-xxxxxx');
      await expect(hint).toContainText('device ID');
    });
  }

  test('the name is shown as text, never as markup', async ({ page }) => {
    mock.recoveryMethod = 'access_point';
    mock.apSsid = '<b>X</b>';
    await page.goto(LOGIN);
    await expect.poll(() => mock.statusHits).toBeGreaterThanOrEqual(1);

    await page.locator('#link-forgot').click();
    await expect(page.locator('#forgot-ap-ssid')).toHaveText('<b>X</b>');
    await expect(page.locator('#forgot-ap-ssid b')).toHaveCount(0);
  });
});
