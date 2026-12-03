---
title: "Troubleshooting"
type: manual
tags: [user-manual]
---

# Troubleshooting

This chapter helps you find the cause of the most common problems.

## Start From the Logs

1. Open the web interface and go to **System Logs**. The terminal shows what the firmware is doing: network connection, USB enumeration, errors from the UPS, NUT clients.
2. Use **Export** to save the log soon after a problem. The board keeps only the most recent lines, and a restart clears them.
3. To keep a longer history, or the lines written just before a restart, enable [remote logging](web-interface.md#remote-logging-syslog) to a syslog server.

For low-level USB problems a serial log helps too: connect the board to a computer and open a serial monitor at 115200 baud. The Arduino Nano ESP32 has no serial port on its USB-C while the firmware runs: use syslog or its UART pins.

## The Yellow Box: Automatic Restarts

The board watches the USB link and recovers it by itself when the UPS stops answering. The steps go from the mildest to the strongest:

1. **Recovery of the USB interface**, without disconnecting the UPS. After repeated errors the attempts are spaced out, from 100 ms up to 2 s.
2. **Power cycle of the USB port:** when a USB request stays stuck, or the UPS keeps failing to send its status, the board switches its USB port off and on. The UPS comes back in a few seconds while the network, the web interface and the NUT server stay up, and NUT clients keep getting the last values meanwhile. The System Log shows `[USB] Control transfer stuck: power-cycling the USB port (cycle N since boot)` or `[USB] INPUT transfer keeps failing: power-cycling the USB port (cycle N since boot)`, and the `[USB] Last 60 s` line counts the cycles.
3. **Automatic restart of the board:** if the recovery does not help, the board restarts. The first restart happens at once, the next ones after 1, 5 and 15 minutes.
4. **Degraded mode:** after 4 restarts in a row without getting the UPS back, the board stops restarting. NUT clients get `ERR DATA-STALE`. Only the UPS coming back gets the board out of it: **unplug and replug the UPS USB cable**. Restarting the board from the web interface does not leave degraded mode.

If the UPS does not show up at all after a boot (power-on, reset, OTA update, saved settings), the board power-cycles its USB port 1 and 2 minutes later, without restarting, and writes one INFO line per cycle in the System Log. Some UPS units are still busy when the board starts and need this second chance.

The yellow box at the top of the web interface shows the last automatic restart and its cause, and after several restarts in a row also the cause of the first one of the series, which is usually the one to look at. The most common causes:

| Cause | Meaning |
| :--- | :--- |
| `control transfer stuck again after the USB port power cycle` | The power cycle did not unlock the UPS, so the board restarted. |
| `too many USB port power cycles in an hour` | More than 12 power cycles in an hour: the board restarted. |
| `UPS not back after the USB port power cycle` | The UPS did not come back within 30 s of the power cycle. |
| `INPUT transfer keeps failing after the USB port power cycle` | The UPS kept failing to send its status within 10 minutes of a power cycle. |
| `INPUT reports stopped after recovery` | The UPS stopped sending its status messages, and the board does not read the same values with its own requests. |
| `INPUT reports stopped, values frozen` | APC Back-UPS BX: 15 s without status messages, so the values are likely frozen. The restart frees the UPS. |
| `Q* replies out of step with commands after 3 USB resets` | Q\* UPS with the Cypress bridge (`0665:5161`): the UPS kept sending data out of step with the commands, three port power cycles did not help. |
| `UPS not enumerated after the automatic restart` | After a restart the UPS did not show up on the USB port, even after two power cycles. |

A line `Last crash` or `Task watchdog: tasks not responding: ...` means the firmware crashed or froze. Export the System Log right away and open an issue with it and the text of the yellow box.

The line `Crash details cannot be saved: the partition table has no coredump partition` appears on boards installed with a very old version and updated only through OTA. Flash the firmware once with the web installer, leaving **"Erase device"** unchecked to keep the settings.

## The UPS Is Not Detected

If the web interface shows no UPS and the LED blinks fast red, check:

1. **ESP32-S3: USB-OTG pads.** On generic boards with two USB-C ports, the two `USB-OTG` pads on the back must be bridged with solder. Without them the `USB` port gives no power and the UPS interface stays off.
2. **ESP32-S3 and Nano ESP32: OTG adapter.** Use a real **USB OTG** adapter. Charge-only adapters lack the internal resistor that tells the board to act as a host. On the Nano, the adapter must also power the board and the UPS port.
3. **ESP32-S3: ports.** Power goes to the `COM`/`UART` port, the UPS to the `USB` port.
4. **ESP32-P4: port.** The UPS goes on the USB 2.0 High-Speed port: header J3 on the Waveshare ESP32-P4-ETH, with all four wires including 5 V (the USB-C port of that board is not a host port), the USB-A socket on the Waveshare ESP32-P4-NANO.
5. **Hubs and boosted cables.** A long cable with a built-in booster contains a hub, which on the ESP32-P4 hides the UPS. See [USB Hubs and Active Extension Cables](hardware.md#usb-hubs-and-active-extension-cables).
6. **The USB cable.** Try another cable: some carry power only.

If the sidebar shows the UPS as **not supported yet**, the board sees it but cannot talk to it yet: see [My UPS is recognized but not supported yet](#my-ups-is-recognized-but-not-supported-yet).

## The UPS Stops Answering From Time to Time

Some UPS models now and then stop answering a USB request:

- **APC Back-UPS BX series:** the APC firmware stops answering at irregular intervals, often several times an hour, and after a power cycle of the port it can stop sending its status altogether. NUT on Linux is affected too.
- **APC Smart-UPS:** a request sometimes stays stuck in the USB stack. The board reads these units more gently (the values the UPS does not send by itself every 10 seconds) to make it rarer.
- **UPS units that drop off the USB bus by themselves** (for example some Powercom models): the same UPS comes back after a few seconds, and NUT clients keep the last values meanwhile.

The board recovers by itself, usually with a power cycle of the USB port (see above). NUT clients may see the data as stale for a few seconds.

## Home Assistant Shows the UPS as Unavailable for a While

Short gaps happen when the board is recovering the USB link or restarting. Check the yellow box for the last automatic restart, and the System Log around that time. If the gaps come back often, open an issue with the System Log export (or the syslog lines) and the USB diagnostics export.

## UPS Recognized, but Values Are Missing

UPS makers fill the USB HID data in slightly different ways. If your UPS uses the generic driver or some values are missing, support can be added:

1. In **System Logs**, press **Export USB Diagnostics**. The board reads every report of the UPS once, then downloads `usb_diagnostics.json`.
2. Open an issue on GitHub with the [UPS Compatibility Report](https://github.com/maverick1982/esp32-nut/issues/new?template=ups_report.yml) form. Give the exact make and model and attach the file.

The same form is welcome when your UPS works well but is not in the list of tested models.

If the UPS reports a wrong value (for example a wrong model name), you can replace it for NUT clients with a [custom variable](web-interface.md#custom-variables). If it reports no power in watts, see [Real power from the rating](web-interface.md#real-power-from-the-rating).

## The UPS Shuts Down Too Early, or Low Battery Never Comes

Some UPS units raise low battery (`LB`) at a charge you would not choose, or never. Turn on [ignorelb](web-interface.md#ignore-the-ups-low-battery-ignorelb) in the **NUT Server** page and set `battery.charge.low` (or `battery.runtime.low`) as a custom variable: the board then decides low battery from those values, for NUT clients and for the automatic shutdown alike.

## NUT Clients Cannot Connect

- **`ERR UNKNOWN-UPS`:** the UPS name in the client does not match the **UPS Name** of the NUT Server page (default `ups`).
- **`ERR ACCESS-DENIED`:** wrong NUT username or password, or a command or setting change with no NUT credentials set on the board. Refused commands are in the System Log with the reason.
- **`ERR DATA-STALE`:** the board has no fresh data from the UPS. See the yellow box and the System Log.
- **Connection refused:** 8 clients are already connected. The System Log lists their addresses. A client that disappeared frees its slot after about 90 seconds.
- **No answer at all:** check the address of the board, and that it is not in access point mode.

## The Web Interface Is Not Reachable

- Look for the board in your router's DHCP table as `esp32-nut-xxxxxx`, or with the hostname you set.
- **ESP32-S3 and Nano ESP32:** a long yellow blink means the board is not on the network. Use the double reset to start the setup access point and check the Wi-Fi settings (see [Initial Configuration](configuration.md)).
- **W5500 module:** in **Ethernet** mode the board stays offline without a cable. If the W5500 does not answer, the board starts on Wi-Fi: the System Log and the W5500 section of the **Network** page say why.
- **ESP32-P4:** check the Ethernet cable and the link LEDs of the port.
- **Forgotten password:** see [Forgotten password](configuration.md#forgotten-password).

## The Web Installer Stops With "Failed to initialize"

The board did not enter download mode by itself. Hold the **BOOT** button while you click **Install** (or while you plug in the USB cable) and release it once the installer connects. On the Arduino Nano ESP32, connect B1 to GND while you reset it. If it still fails, write the release zip with esptool (see [Installation](installation.md#method-b-release-zip-and-esptool)).

## The ESP32-P4 Does Not Start After the Installation

The image for the wrong chip revision is refused by the bootloader. Install the other ESP32-P4 image (see [Chip revision](hardware.md#chip-revision-two-images)).

## My UPS Is Recognized but Not Supported Yet

- **Q\* UPS with another USB adapter** (`phoenix`, `ippon`, `sgs`, … in NUT): only the `krauler`, `fabula`, `hunnox` and `cypress` USB transports work so far. Open an issue with the USB diagnostics export.
- **UPS with a USB serial port** (USB CDC-ACM, or an XR21V1410 bridge such as the APC SRV2KI-E): the board recognizes it and shows its USB interfaces in the System Log, but runs no protocol on it yet.
- **UPS behind a USB-to-serial converter** (CH340, FT232, …), or with only an RS-232 or RJ45 serial port: not supported.
