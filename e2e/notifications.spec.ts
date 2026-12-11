import { test, expect, Page } from '@playwright/test';
import { serveIndex, clickTab } from './support/webui';

interface NotificationSettings {
  on_battery: boolean;
  on_battery_reminder_minutes: number;
  back_online: boolean;
  on_startup: boolean;
  smtp_enabled: boolean;
  smtp_server: string;
  smtp_port: number;
  smtp_tls: boolean;
  smtp_username: string;
  smtp_password: string;
  smtp_email_from: string;
  smtp_email_to: string;
}

const defaults: NotificationSettings = {
  on_battery: true,
  on_battery_reminder_minutes: 0,
  back_online: true,
  on_startup: false,
  smtp_enabled: false,
  smtp_server: '',
  smtp_port: 465,
  smtp_tls: true,
  smtp_username: '',
  smtp_password: '',
  smtp_email_from: '',
  smtp_email_to: '',
};

test.describe('Notifications settings', () => {
  let saved: NotificationSettings;
  let posts: NotificationSettings[];

  test.beforeEach(async ({ page }) => {
    await serveIndex(page);
    saved = { ...defaults };
    posts = [];
    await page.route('**/api/notifications', async route => {
      if (route.request().method() === 'GET') return route.fulfill({ json: saved });
      if (route.request().method() === 'POST') {
        const body = route.request().postDataJSON() as NotificationSettings;
        posts.push(body);
        saved = { ...body };
        return route.fulfill({ json: { success: true } });
      }
      return route.fallback();
    });
  });

  test('loads, edits, and saves the recurring on-battery reminder interval', async ({ page }) => {
    saved.on_battery_reminder_minutes = 30;
    await page.goto('http://esp32.local/');
    await clickTab(page, 'notifications');

    const interval = page.locator('#notifications-on-battery-reminder');
    await expect(interval).toHaveValue('30');
    await expect(page.locator('#row-onbattery-reminder')).toContainText('0 to disable');

    const smtpGroups = page.locator('.smtp-fields > .form-group');
    for (const indexes of [[0, 1, 2], [3, 4], [5, 6]]) {
      const boxes = await Promise.all(indexes.map(i => smtpGroups.nth(i).boundingBox()));
      expect(boxes.every(Boolean)).toBe(true);
      for (const box of boxes.slice(1)) expect(Math.abs(box!.y - boxes[0]!.y)).toBeLessThan(1);
    }
    const actionBoxes = await Promise.all([
      page.locator('#btn-save-notifications').boundingBox(),
      page.locator('#btn-test-smtp').boundingBox(),
    ]);
    expect(actionBoxes.every(Boolean)).toBe(true);
    expect(Math.abs(actionBoxes[0]!.y - actionBoxes[1]!.y)).toBeLessThan(1);

    const reminderBackground = await interval.evaluate(el => getComputedStyle(el).backgroundColor);
    const smtpPortBackground = await page.locator('#smtp-port').evaluate(el => getComputedStyle(el).backgroundColor);
    expect(reminderBackground).toBe(smtpPortBackground);

    await interval.fill('45');
    await page.locator('#btn-save-notifications').click();
    await expect(page.locator('#notifications-status')).toContainText('saved');
    expect(posts).toHaveLength(1);
    expect(posts[0].on_battery_reminder_minutes).toBe(45);
  });

  test('allows zero to disable reminders and rejects invalid intervals', async ({ page }) => {
    await page.goto('http://esp32.local/');
    await clickTab(page, 'notifications');
    const interval = page.locator('#notifications-on-battery-reminder');

    await interval.fill('0');
    await page.locator('#btn-save-notifications').click();
    await expect(page.locator('#notifications-status')).toContainText('saved');
    expect(posts[0].on_battery_reminder_minutes).toBe(0);

    await interval.fill('-1');
    await page.locator('#btn-save-notifications').click();
    await expect(page.locator('#notifications-status')).toContainText('whole reminder interval');
    expect(posts).toHaveLength(1);
  });
});
