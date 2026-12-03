---
title: "Initial Configuration"
type: manual
tags: [user-manual]
---

# Initial Configuration

This chapter connects the board to your network and secures the web interface. The steps differ between the boards with Wi-Fi (ESP32-S3, Arduino Nano ESP32) and the ESP32-P4 (Ethernet only).

## ESP32-S3 and Nano ESP32: Wi-Fi Setup

### 1. Start the setup access point

The board offers its own Wi-Fi network, the **setup access point**, to receive your Wi-Fi settings.

- **First boot:** with no Wi-Fi settings saved, the access point starts **automatically**.
- **Later:** the access point never starts by itself, not even when the Wi-Fi signal is lost. To start it, use a **double reset**:
  1. power the board;
  2. **within 3 seconds**, unplug the power;
  3. plug it in again: the board starts in access point mode.

Then, from a phone or a computer:

1. connect to the Wi-Fi network **`NUT_ESP32_Config`**;
2. enter the password **`12345678`**.

### 2. Open the setup page

A captive portal page usually opens by itself. If it does not, open a browser and go to `http://192.168.4.1`.

In access point mode the web interface is open **without login** and gives full access (credentials, settings, OTA, UPS commands). Keep the access point session short.

### 3. Enter your Wi-Fi network

1. Open the **Network** page.
2. In **Connection Setup**, type the name of your Wi-Fi network in **Network Name (SSID)** and its password in **Security Key**.
3. Press **Initialize Connection**. The board saves the settings and restarts on your network.

When several access points share the same network name (mesh systems, repeaters), the board joins the one with the strongest signal, also when it reconnects.

If the name or the password is wrong, the board does not go back to access point mode by itself: use the double reset again.

With valid settings saved, the board leaves access point mode on its own when no device has been connected to it for 10 minutes. While a device stays connected, it stays in access point mode.

> [!NOTE]
> While the board is in access point mode it is not on your home network, so Home Assistant and other NUT clients cannot reach it. With valid settings the NUT server stays on, but only for devices connected to the access point.

### 4. Find the board on your network

The board gets its address from your router (DHCP). In the router's DHCP table it appears as **`esp32-nut-xxxxxx`** (the last 3 bytes of its MAC address), or with the hostname you choose later in the **Network** page. To always find it at the same address, reserve one for its MAC address in the router.

## ESP32-S3: Wired Ethernet with a W5500

With a W5500 module wired to the board, or a board with one built in (see [Hardware Requirements](hardware.md#esp32-s3-ethernet-with-a-w5500-module)), the board can use the cable instead of Wi-Fi. The module is off by default.

1. Set up Wi-Fi first, or stay connected to the setup access point. A new board with a built-in W5500 also starts in access point mode.
2. In the **Network** page, section **Ethernet module (W5500)**, turn on **Use a W5500 module**.
3. Enter the GPIOs of SCK, MOSI, MISO and CS, and of INT and RST if they are wired. The grey values (SCK 12, MOSI 11, MISO 13, CS 10, INT 9, RST 14) are only an example for an external module.
4. Choose the **Link to use**:
   - **Automatic** (the default): Ethernet when the cable has a link and gets an address, otherwise Wi-Fi. If you unplug the cable, the board switches to Wi-Fi within 30 s, and goes back to Ethernet when you plug it in again. If the cable has a link but the router gives it no address, the board stays on Wi-Fi and tries the cable again when you replug it, or after 5 minutes. The switch needs a configured Wi-Fi network: it never goes to or from the access point.
   - **Ethernet:** cable only. Without a cable the board stays offline and says so in the System Log.
   - **Wi-Fi:** Wi-Fi only, the W5500 is not used.
5. Press **Save W5500 settings**. The board restarts.

Good to know:

- **Wrong pins cannot lock you out.** If the W5500 does not answer, the board starts on Wi-Fi in every mode (or in access point mode when Wi-Fi is not configured), and the System Log and the W5500 section say why. The double reset always starts the access point.
- **Same address on both links.** The W5500 uses the Wi-Fi MAC address, so the router sees one device and gives it the same address by cable and by Wi-Fi: one DHCP reservation covers both. The board never holds an address on both links at once: going back to Ethernet, it turns Wi-Fi off first, so it is offline for a few seconds.
- **After a switch** the NUT server closes the open sessions, so Home Assistant and `upsmon` reconnect at once. Hostname, NUT, syslog and NTP settings apply to both links.

## ESP32-P4: Ethernet Setup

There is no access point and no Wi-Fi setup:

1. plug in the Ethernet cable. Without it the board has no network at all and waits for the link (the serial log repeats `No Ethernet link for N s` every minute);
2. find the board in the router's DHCP table as **`esp32-nut-xxxxxx`**;
3. open its address in the browser and continue with the web login below.

The NUT server starts with the default settings: UPS name `ups` and no NUT credentials, so NUT clients can read the data but cannot run commands until you set them (see [NUT Server Settings](#nut-server-settings)).

## Web Interface Login

The web interface is protected by a username and a password.

### Create the credentials

The first visit to the web interface from your network shows only the **Create credentials** form. Whoever creates them first becomes the administrator, so do it right after the installation.

- **Username:** 1 to 32 printable characters.
- **Password:** 8 to 64 bytes. Plain ASCII characters take 1 byte each, accented letters and emoji 2 to 4.

The password is stored as a salted PBKDF2-SHA256 hash, never in clear text.

### Sessions

- Every page and every API needs the login, firmware updates included.
- A session ends after 30 minutes without requests and at every restart. An open page keeps polling the board, so it stays signed in while it is open.
- Tick **Remember me** when you sign in to stay signed in for 30 days from your last visit, across restarts and firmware updates: each visit renews it. At most 8 devices can be remembered: signing in on a 9th signs out the oldest one.
- **Log out** in the sidebar signs out this device. **Log out of all devices** closes every session, remembered ones included.
- After 5 wrong passwords in a row, each further attempt waits 1 s, then 2, 4… up to 60 s. There is no permanent lockout, and the NUT server keeps running.

> [!WARNING]
> The web interface is served over plain HTTP: passwords travel unencrypted on the network. Use it on a trusted network and do not reuse a password you use elsewhere.

### Change the credentials

Open the **Web Login** page, enter the current password and the new username and password, then press **Save credentials**. Saving signs out every other device; this one stays signed in.

The web credentials are separate from the NUT credentials (**NUT Server** page): changing one does not change the other.

### Forgotten password

The **Forgot your password?** link under the sign-in form shows the steps for your board.

**ESP32-S3 and Nano ESP32 (boards with Wi-Fi):**

1. Use the double reset to start the `NUT_ESP32_Config` access point.
2. Connect to it, open the web interface and go to the **Web Login** page.
3. Set the new credentials with **Reset credentials**: no current password is needed. All sessions are closed.
4. Restart the board to go back to your network. It also goes back by itself 10 minutes after the last device disconnects from the access point.

**ESP32-P4 (no Wi-Fi):** a double reset (power off and on again within 3 seconds) opens a 10-minute window. Reload the sign-in page during that window: it lets you create new credentials without the current password. If nobody replaces them, the current credentials keep working.

Entering access point mode does not erase the web credentials, and changing only the Wi-Fi settings keeps them too.

## NUT Server Settings

Open the **NUT Server** page to set what NUT clients use to connect:

- **UPS Name:** the name clients use to address the UPS (default `ups`), as in `upsc ups@192.168.1.50`. It cannot be empty and accepts printable characters without spaces, `"`, `\`, `#` and `@`.
- **Username** and **Password:** the NUT credentials. They are optional, and go together.
  - **Without them**, NUT clients can read every value, but they cannot run commands or change UPS settings: they get `ERR ACCESS-DENIED`, as NUT's `upsd` does when `upsd.users` has no users. The page warns you about it.
  - **With them**, a client that logs in with these credentials can run commands and change settings (`upscmd`, `upsrw`, Home Assistant actions).

Press **Save Credentials**. The settings apply at once, with no restart: when the UPS name or the credentials change, the board closes the open NUT sessions, and clients log in again with the new values. To keep the saved password, leave **Password** empty. **Remove NUT credentials** clears both after a confirmation.

---

Next step: a tour of the [Web Interface](web-interface.md), or go straight to [Client Integration](integration.md).
