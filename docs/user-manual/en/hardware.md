---
title: "Hardware Requirements"
type: manual
tags: [user-manual]
---

# Hardware Requirements

ESP32-NUT uses the USB host controller built into some Espressif chips to talk to the UPS. The choice of board matters.

## Supported Boards

| Board | Network | Status LED | Notes |
| :--- | :--- | :--- | :--- |
| **ESP32-S3** development board (e.g. ESP32-S3 DevKitC-1 and compatible boards with two USB-C ports) | Wi-Fi, or Ethernet with a W5500 module | Yes (RGB LED on GPIO 48, if present) | The most common setup. |
| **Waveshare ESP32-S3-ETH** / **ESP32-S3-POE-ETH** | Built-in W5500 Ethernet (PoE with the module), or Wi-Fi | Not known | Uses the ESP32-S3 image. See [Ethernet with a W5500 module](#esp32-s3-ethernet-with-a-w5500-module). |
| **Arduino Nano ESP32** | Wi-Fi, or Ethernet with a W5500 module | No | Its own image. The UPS goes on its USB-C port. |
| **Waveshare ESP32-P4-ETH** (also the PoE version) | Ethernet | No | UPS on the 4-pin header J3. |
| **Waveshare ESP32-P4-WIFI6-POE-ETH** | Ethernet | No | Its ESP32-C6 Wi-Fi chip is not used: the board runs on Ethernet. |
| **Waveshare ESP32-P4-NANO** | Ethernet | No | UPS on its USB-A socket. Its ESP32-C6 is not used either. |
| Other ESP32-P4 boards following the Espressif reference design (IP101 PHY) | Ethernet | No | A board wired differently needs its own profile: open an issue. |

> [!WARNING]
> Standard ESP32 boards (e.g. ESP32-WROOM-32), ESP32-C3 and ESP8266 **will not work**: they have no USB host controller.

## ESP32-S3: Wiring and Power

Generic ESP32-S3 boards with two USB-C ports (labeled `COM`/`UART` and `USB`) need a small preparation, with no wires on the GPIO pins:

1. **Enable host mode ("USB-OTG" pads):** on the back of the board, bridge the two pads labeled `USB-OTG` with a drop of solder. This sends 5 V to the `USB` port, so it can power the USB interface of the UPS.
2. **Enable the status LED ("RGB" pads, optional):** if the board has an RGB LED, bridge the `RGB` pads to turn it on.

Then connect:

- **Power:** a USB wall charger to the `COM` (or `UART`) port.
- **UPS:** a **USB-C OTG** adapter in the `USB` port, and the UPS USB cable into the adapter.

## Arduino Nano ESP32: Wiring and Power

The Nano has a single USB-C port, and the firmware gives it to the UPS:

- **UPS:** a **USB-C OTG adapter** with a USB-A socket for the UPS and a USB-C power input. The UPS needs the 5 V line (VBUS) as well as the data wires, so the adapter must power both the board and the UPS port. Tested with an Apple 5 W USB-A charger and two CyberPower UPS units (CP1500PFCLCDa and CP685AVRG). Use a power supply suitable for both the Nano and the UPS.
- **Network:** Wi-Fi, or a W5500 module on the free pins D10-D13.
- **No serial port while the firmware runs:** the USB-C port is busy with the UPS. For diagnostics use the System Log in the web interface, remote syslog or the UART pins.
- **First install and recovery:** put the Nano in download mode by connecting **B1 to GND** while you reset it (see [Installation](installation.md)).

## ESP32-P4: Wiring and Power

- **UPS:** on the USB 2.0 High-Speed port.
  - On the **Waveshare ESP32-P4-ETH** it is the 4-pin header **J3**. Use a JST 1.25 mm 4-pin to USB-A socket cable with **all four wires**: the UPS needs the 5 V line to detect the host, and does not show up with only GND, D- and D+. The USB-C port of this board is not a host port: an OTG adapter on it never sees the UPS.
  - On the **Waveshare ESP32-P4-NANO** it is the USB-A socket: plug the UPS cable straight in.
- **Network:** an Ethernet cable. The board gets its address from your router (DHCP). There is no Wi-Fi and no setup access point.
- **Power:** from the board's USB-C port, or from PoE on the PoE versions.

### Chip revision: two images

The ESP32-P4 comes in different chip revisions, and each one needs its own firmware image:

| Image | Chip revision | Hardware tests |
| :--- | :--- | :--- |
| ESP32-P4 v3.1 or later | v3.1 and later (current production) | Tested on a v3.2 board, with a UPS |
| ESP32-P4 before v3 | v1.x (early boards) | Tested on a v1.3 board, with a UPS |

To find the revision, run `esptool chip-id` (`esptool.py chip_id` with esptool v4): the output says, for example, `Chip is ESP32-P4 (revision v1.3)`. The serial boot log shows it too, as `chip revision: v1.3`. Revisions v2.x and v3.0 are not supported by either image.

An image for the wrong revision is refused, by the bootloader on a full install and by the board on an OTA update, so you can simply install the other one.

## ESP32-S3: Ethernet with a W5500 Module

An ESP32-S3 (the Nano ESP32 included) can use wired Ethernet through a **W5500** SPI module: an external module wired to the board, or a board with one built in. There is no common pinout among these boards, so you always enter the pins yourself in the **Network** page (see [Initial Configuration](configuration.md#esp32-s3-wired-ethernet-with-a-w5500)).

- **Wires:** SCK, MOSI, MISO and CS are required; INT and RST are optional. Power the module from 3.3 V and connect GND. Without INT the board reads the chip at regular intervals; without RST there is no hardware reset of the module.
- **Pins that cannot be used** (the page refuses them): GPIO 19-20 (USB port of the UPS), 22-25 (not present on the ESP32-S3), 26-37 (flash and PSRAM), 43-44 (serial console), the status LED pins and the same GPIO in two fields.
- **Strapping pins** (GPIO 0, 3, 45, 46) are allowed with a warning: the board may not start if the module pulls one of them high or low at power-on.

Known pins (check them against the schematic of your board):

| Board | SCK | MOSI | MISO | CS | INT | RST | UPS USB port |
| :--- | :-: | :-: | :-: | :-: | :-: | :-: | :--- |
| External module on an ESP32-S3 DevKit (tested) | 12 | 11 | 13 | 10 | 9 | 3 | `USB` port of the DevKit |
| Waveshare ESP32-S3-ETH / ESP32-S3-POE-ETH (tested with the PoE module) | 13 | 11 | 12 | 14 | 10 | 9 | USB-C, not documented as a host port: an OTG adapter may be needed |
| LilyGO T-ETH-Lite S3 | 10 | 12 | 11 | 9 | 13 | 14 | Not known |

## USB Hubs and Active Extension Cables

A long USB cable with a built-in booster contains a USB hub.

- **ESP32-P4:** on the High-Speed port, a high-speed hub hides the UPS (a full-speed device): the USB host stack cannot reach a full-speed device behind a high-speed hub. Use a passive cable, or put a full-speed-only USB isolator (based on the ADuM3160) between the board and the cable.
- **ESP32-S3:** its USB port is full-speed only, so such a cable should work without the isolator (not tested).

## The UPS

ESP32-NUT supports:

- UPSes that use the standard **USB HID Power Device Class**, the ones NUT handles with the `usbhid-ups` driver. Many models from Eaton/MGE, APC, CyberPower, Powercom, Legrand, Powerwalker, Vertiv and others are tested. A UPS that is not recognized uses a generic driver that reads the standard values.
- **Q\* UPS units** (Megatec/Q1 family), the ones NUT handles with `nutdrv_qx` and the `krauler`, `fabula`, `hunnox` or `cypress` USB subdriver: units with USB ID `0001:0000` (Krauler, Fideltronik/MEC LUPUS, Hunnox, …) and units with the Cypress USB bridge, such as the Voltronic Power units with USB ID `0665:5161` sold as Legrand KEOR SP, IPPON, Cleanline, Powerwalker and other brands.

The full list of tested models is in the [README](https://github.com/maverick1982/esp32-nut#-supported-ups-devices).

Not supported yet:

- Q\* UPS units with other USB adapters (`phoenix`, `ippon`, `sgs`, … in NUT). The board recognizes them and the web interface says they are not supported yet.
- UPSes with a USB serial port (USB CDC-ACM, or an XR21V1410 bridge such as the APC SRV2KI-E). The board recognizes them and the web interface says so, but runs no protocol on them yet.
- UPSes that only have an RS-232 port or an RJ45 serial cable.

The UPS needs a real USB port (usually type B, the square one found on printers).

## 3D Printed Case (Optional)

A compact case for the ESP32-S3 board is available for free:

- [**Printables**](https://www.printables.com/model/1794471-case-esp32-nut-server-bridge)
- [**Thingiverse**](https://www.thingiverse.com/thing:7389257)

The source models and CAD files are in the [`hardware/case`](https://github.com/maverick1982/esp32-nut/tree/main/hardware/case) folder of the repository.
