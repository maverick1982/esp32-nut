---
title: "Web Interface"
type: manual
tags: [user-manual]
---

# Web Interface

Open the address of the board in a browser and sign in (see [Initial Configuration](configuration.md#web-interface-login)). The sidebar lists the pages described below.

The open page is part of the address (`/#nut`, `/#board`, …): the browser's back and forward buttons move between pages, a reload keeps the page you were on, and you can bookmark a page.

## Sidebar and Status Banner

The sidebar shows:

- the firmware version;
- the state of the network link (Wi-Fi or Ethernet) and of the UPS;
- **Time:** the board time. Green when the board has the network time and a time zone other than UTC; amber with **not synced**, or while the zone is still UTC (what a full erase leaves, so the times in the logs would be in UTC). Click it to open the time settings;
- **Uptime:** how long the board has been running. Hover over it to see the reason of the last reset and of the last restart the firmware did by itself;
- the signed-in user, with **Log out** and **Log out of all devices**.

A yellow box at the top of the page appears when something needs your attention:

- the UPS is not answering and its data are stale;
- the last automatic restart and its cause, for example `too many USB port power cycles in an hour`, and, after several restarts in a row, the cause of the first one of the series;
- the last crash or watchdog reset, with the task that stopped responding;
- degraded mode, when automatic restarts are suspended.

A restart you start from **Board Settings → Restart board** is not shown as an automatic restart.

See [Troubleshooting](troubleshooting.md#the-yellow-box-automatic-restarts) for what each message means.

When a newer release is out, a notice says so (see [Updating the Firmware](installation.md#updating-the-firmware-ota)).

## UPS Telemetry

The live data of the UPS:

- **UPS Status** (for example `OL` on line, `OB` on battery, `LB` low battery);
- **Battery Charge**, **UPS Load** and **Real Power**. A value the UPS does not report shows `--`;
- a table with every variable the UPS reports, its value and its NUT description.

The page also shows what NUT clients see when you set [custom variables](#custom-variables):

- a row whose value you replace keeps the UPS value and gets an amber **NUT clients** chip with the value clients receive;
- a variable the UPS does not report gets a cyan **Added** chip;
- your description appears under the NUT description, the panel header sums up the custom variables, and the cards show a mark. Each chip, mark and the summary opens the record on the **NUT Server** page.

When the board computes `ups.realpower` itself (see [Real power from the rating](#real-power-from-the-rating)), the **Real Power** card and the `ups.realpower` row show an **≈ Estimated** badge, with the source and the formula in its tooltip.

Boxes on this page tell you when the UPS is not fully supported:

- a UPS that is not recognized uses the generic driver, and a banner asks you to export the USB diagnostics and open an issue (see [Troubleshooting](troubleshooting.md#ups-recognized-but-values-are-missing));
- a Q\* UPS with a USB adapter that is not supported yet, or a UPS with a USB serial port, is recognized and the page says it is not supported yet.

## UPS Commands

The commands the UPS supports, as with NUT's drivers:

- **Tests & beeper:** battery and panel tests and beeper commands. The result of the last battery test is shown at the top.
- **Power control:** load and shutdown commands (`load.off`, `shutdown.return`, `shutdown.stayoff`, …). They ask for a confirmation first.

The list depends on the UPS model. With no UPS connected the page says so.

## UPS Settings

The UPS parameters you can change (`upsrw` in NUT), with their current values: for example low battery thresholds, transfer voltages, battery date and shutdown delays.

- The values are read from the UPS when the page opens and after each **Apply**. Changes take effect immediately.
- Parameters that switch outlets, bypass or ECO mode ask for a confirmation first.
- Values kept on the board, such as `ups.delay.*` and outlet names, have a **Reset to default** button.
- A variable with a custom value (see [NUT Server](#nut-server)) is read-only here, with a link to the NUT Server page.

## Network

One section for each network link of the board:

- **Wi-Fi** (ESP32-S3, Nano ESP32): connection status, network name (SSID), signal, IP address, gateway, MAC address and DHCP. **Connection Setup** changes the Wi-Fi network: type the network name and its password, then press **Initialize Connection**. The board saves the settings and restarts.
- **Ethernet** (ESP32-P4): connection status, link speed, cable, IP address, gateway, MAC address and DHCP.
- **Ethernet module (W5500)** (ESP32-S3, Nano ESP32): the switch **Use a W5500 module**, the **Link to use** (Automatic, Ethernet, Wi-Fi) and the GPIOs of the module. The section also says why the board is on Wi-Fi when it falls back to it. Saving restarts the board. See [Wired Ethernet with a W5500](configuration.md#esp32-s3-wired-ethernet-with-a-w5500).
- **Hostname:** the name the board sends to your router, for every link. Use 1 to 32 letters, digits and hyphens, with no hyphen at the start or end. Leave it empty to use the default `esp32-nut-xxxxxx`. Press **Save Hostname**: the board restarts with the new name.

When the board stops answering, the last values stay on the page greyed out, with "No answer for N s".

## NUT Server

### NUT Server Credentials

The **UPS Name** and the NUT **Username** and **Password** used by NUT clients. They apply at once, with no restart. See [NUT Server Settings](configuration.md#nut-server-settings).

### Custom variables

Values that NUT clients see in place of the ones reported by the UPS, or as extra variables when the UPS does not report them. They work like `override.*` in NUT's `ups.conf`. Examples:

- set `ups.model` to the real model name when the UPS reports a wrong one;
- add `battery.date` with the date on the battery label;
- set `ups.mfr`, `ups.model` and `ups.serial` to fixed values, so Home Assistant keeps the same device and its history when you replace the UPS.

How it works:

- Up to 16 variables, each with a **Key**, a **Value** and an optional **Description**. The value and the description accept printable ASCII, up to 64 characters.
- Only NUT clients see them. The dashboard, the automatic shutdown and the rest of the board keep using the real values of the UPS, with two exceptions: the [real power estimate](#real-power-from-the-rating) and the thresholds of [ignorelb](#ignore-the-ups-low-battery-ignorelb). The UPS Telemetry page shows them next to the real values.
- NUT clients also see `driver.parameter.override.<variable>`, as with NUT.
- A custom value for `ups.mfr`, `ups.model` or `ups.serial` also applies to `device.mfr`, `device.model` and `device.serial`.
- A writable variable with a custom value becomes read-only for `upsrw` and in the UPS Settings page.
- `ups.status`, `ups.status.*`, `device.type`, `driver.parameter.*` and `driver.flag.*` cannot be set.
- With no UPS connected, NUT clients get `ERR DATA-STALE` as usual, custom variables included.

Changes are saved on the board and applied at once, with no restart. They are kept across restarts and OTA updates.

### Real power from the rating

Some UPS units report the load in percent but not the power in watts, nor their nominal power. Add the rating on the label as a custom variable, `ups.realpower.nominal` in W or `ups.power.nominal` in VA, and the board publishes `ups.realpower` = load × nominal power (× 0.6 for VA), updated with every new load reading.

- A custom nominal power wins over the one the UPS reports. UPS units that measure or compute their own power are never touched.
- The estimate is right only if the UPS gives the load as a percentage of its watts; if it gives it as a percentage of the VA, the estimate is too high.
- Remove the variable and the estimate goes away.

### Ignore the UPS low battery (ignorelb)

A switch above the custom variables, off by default, that works like `ignorelb` in NUT's `ups.conf`. Use it when the UPS raises low battery (`LB`) too early, too late or never.

- With the switch on, the board drops the `LB` of the UPS and sets `LB` itself when `battery.charge` falls below `battery.charge.low`, otherwise when `battery.runtime` falls below `battery.runtime.low`.
- Set the thresholds as custom variables, for example `battery.charge.low` = `30`. Each value is the custom variable when set, otherwise the one of the UPS.
- The resulting `ups.status` is the same for NUT clients, the dashboard and the [automatic shutdown](#automatic-shutdown).
- NUT clients see `driver.flag.ignorelb` = `enabled`, as with NUT.
- If neither pair of values is available, the board keeps the `LB` of the UPS, the page lists the missing keys and the System Log writes a warning.

## Board Settings

Settings of the board itself, kept after a restart. The top line shows the board model.

### Status LED (ESP32-S3)

Turn the LED off, or choose its brightness from 1 to 5. Changes apply at once. When off, the LED stays dark in every state. The section appears only on boards with a status LED. See [Status LED](status-led.md).

### Q\* UPS driver

Shown only with a Q\* UPS (Megatec/Q1 family) connected:

- **Detected protocol:** the protocol that answered the board.
- **Protocol:** leave it on **Automatic** unless NUT needs a specific one for your model, as `protocol` in `ups.conf`. Some protocols answer the same probe (`hunnox` is detected as `megatec`), as in NUT.
- **novendor:** do not ask the UPS for vendor information, as `novendor` in `ups.conf`.

Press **Save**: the options apply at once, with no restart. A wrong value leaves the UPS without data but does not lock you out: set **Automatic** again.

### Automatic shutdown

**Shut down the UPS on low battery**, off by default. With the option on, when the UPS is on battery and reports low battery (`OB LB`), the board sends `shutdown.default` to the UPS once, even with no NUT client connected. It does not send it again until the UPS is back on line (`OL`).

- Use it for UPSes that power devices without a NUT client, such as a TV or an audio system.
- The threshold is the one of the UPS, `battery.charge.low` / `battery.runtime.low`, in the UPS Settings page, or the custom variables when [ignorelb](#ignore-the-ups-low-battery-ignorelb) is on.
- The command and its outcome appear in the System Log as `[CMD] Automatic shutdown: ...`.
- If the UPS has no shutdown command, or no UPS is connected, the switch is disabled and the page says why.
- Whether the UPS turns its outlets back on when power returns depends on the model.

This is a board setting, not a UPS variable: NUT clients cannot see or change it, and `upsmon` keeps working as before.

### Firmware updates

**Check for updates when the Web UI opens**, on by default. When you open the web interface, your browser asks GitHub for the latest release, at most once every 6 hours, and shows a notice when a newer version exists. The board itself never connects to the Internet for updates. See [Updating the Firmware](installation.md#updating-the-firmware-ota).

### Time

- **Get the time from an NTP server** (on by default), the **Server** (default `pool.ntp.org`) and the **Time zone**, from a list with automatic daylight saving time (default UTC).
- **Use the NTP server from DHCP** (off by default): the board syncs with the NTP server your router announces (DHCP option 42). The server you typed is used when the router announces none (static IP, access point mode), or when the router's server does not answer within 60 seconds.
- The section shows whether the time is synchronized, the board time, and the server in use with where it comes from.
- Changes apply at once, with no restart.

The time is only shown and written in the logs: logins, sessions and timeouts do not depend on it. Without Internet access the board works as before, and the log lines just carry no time.

### Restart board

**Restart** restarts the board after a confirmation, and the page reloads once the board is back, in about 15 seconds. The web interface and the NUT clients disconnect meanwhile; the UPS keeps running and its settings are not changed. This restart is not counted among the automatic ones.

## Web Login

Change the username and password of the web interface. See [Change the credentials](configuration.md#change-the-credentials). In access point mode the page shows **Reset credentials**, which needs no current password.

## System Logs

The System Log of the board, in a terminal:

- **Auto-refresh** keeps it updated; **Refresh** reads it once; **Clear** empties the view.
- **Export** downloads the log as a file.
- **Export USB Diagnostics** downloads `usb_diagnostics.json`, with the USB descriptor of the UPS, the reports it answered and the state of the USB link. Before the download, the board reads once every FEATURE report of the UPS, including the ones it does not use for NUT, so one file gives a complete picture. For a Q\* UPS the file also has the commands sent and the answers, and for a UPS with a USB serial port its USB interfaces. Attach it when you report a problem with a UPS.

Once the board has the network time, each line shows the board time. Otherwise the terminal uses the time of your browser. At regular intervals `[DIAG]` lines sum up the UPS values and the free memory of the board; at boot they also give the reset reason and the last automatic restart.

The board keeps only the most recent lines in memory, and a restart clears them. To keep a longer history, use remote logging.

### Remote logging (syslog)

Sends a copy of the System Log to a syslog server over UDP. It is off by default.

- **Server** and **UDP port** (default 514).
- **Format:** RFC 3164 (default) or RFC 5424.
- **Facility** (default `local0`), **Minimum level** (default INFO) and **Max lines per second** (default 10).

The panel shows the state and how many lines were sent, failed, rate-limited or dropped. The **Syslog** indicator next to Auto-refresh shows the state too.

- Lines are sent by a background task: they never delay the UPS or the NUT server.
- Lines written before the network is up are sent once the connection is ready. Nothing is sent in access point mode.
- With the time synchronized, each line carries the time it was written. RFC 5424 lines always carry the hostname; RFC 3164 lines carry it once the time is synchronized.
- Settings are saved on the board and apply without a restart.

> [!WARNING]
> UDP syslog is not encrypted and has no delivery receipt. Anyone on the network can read the lines, including the usernames of failed logins. If the server stops while the network is up, the state can keep showing it as active.

## Firmware OTA

The update page: installed and latest version, **Check now**, **Install vX.Y.Z** and **Download** when a newer release exists, and an upload area for the zip or the `-ota.bin` of your board. See [Updating the Firmware](installation.md#updating-the-firmware-ota).
