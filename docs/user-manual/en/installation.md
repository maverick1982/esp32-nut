---
title: "Installation"
type: manual
tags: [user-manual]
---

# Firmware Installation

There are three ways to install ESP32-NUT: the web installer (recommended), the release zip with `esptool`, or a build from source with PlatformIO. Later updates are installed over the network from the web interface (OTA).

## Method A: Web Installer (Recommended)

No software to install: the browser flashes the board.

> [!IMPORTANT]
> The web installer needs a Chromium-based browser (**Google Chrome, Microsoft Edge, Brave**). Firefox and Safari do not support the Web Serial API it uses.

1. Connect the board to your computer with a data cable: the `COM` (or `UART`) port on an ESP32-S3, the USB-C port on an ESP32-P4 or an Arduino Nano ESP32.
2. **Arduino Nano ESP32 only:** put it in download mode by connecting **B1 to GND** while you reset it.
3. Open the [**ESP32-NUT Web Installer**](https://maverick1982.github.io/esp32-nut/).
4. Press the button for your board:
   - the button for generic **ESP32-S3** boards (the Waveshare ESP32-S3-ETH included);
   - the button for the **Arduino Nano ESP32**;
   - for an **ESP32-P4**, the button for your chip revision, **v3.1 or later** or **before v3** (see [Chip revision](hardware.md#chip-revision-two-images)).
5. Choose the serial port of the board (often named "USB to UART Bridge", "USB Serial" or "USB JTAG/serial debug unit").
6. When the installer asks **"Do you want to erase the device before installing?"**:
   - leave **"Erase device"** unchecked to keep the network, NUT and web login settings of a board that already runs ESP32-NUT;
   - check it for a clean install. The board then starts as on its first boot (on boards with Wi-Fi, as the `NUT_ESP32_Config` setup access point).
7. Wait for the end of the installation: the board restarts by itself.

The installer always installs the latest release.

If the installer finds the board but stops with **"Failed to initialize"**, the board did not enter download mode by itself. Hold the **BOOT** button while you click **Install** (or while you plug in the USB cable) and release it once the installer connects. If it still fails, write the release zip with esptool (Method B).

## Method B: Release Zip and esptool

Every [release](https://github.com/maverick1982/esp32-nut/releases) has one zip per board:

| Zip | Board |
| :--- | :--- |
| `esp32-nut-vX.Y.Z.zip` | ESP32-S3 |
| `esp32-nut-vX.Y.Z-arduino-nano-esp32.zip` | Arduino Nano ESP32 |
| `esp32-nut-vX.Y.Z-esp32-p4-eth.zip` | ESP32-P4 v3.1 or later |
| `esp32-nut-vX.Y.Z-esp32-p4-eth-v1.zip` | ESP32-P4 before v3 |

Inside, `firmware.factory.bin` is the complete image to write at address `0x0`:

```bash
esptool write-flash 0x0 firmware.factory.bin
```

With esptool v4 the command is `esptool.py write_flash 0x0 firmware.factory.bin`. The `README.txt` file in the zip explains the other files.

Next to each zip, the release also has a `-ota.bin` file per board (for example `esp32-nut-vX.Y.Z-ota.bin` for the ESP32-S3). It is the same `firmware.bin` that is inside the zip, ready for an OTA update.

## Method C: Build with PlatformIO (Advanced)

To change the code or test a development branch:

1. Install [Visual Studio Code](https://code.visualstudio.com/) with the **PlatformIO IDE** extension, and Git.
2. Clone the repository:
   ```bash
   git clone https://github.com/maverick1982/esp32-nut.git
   ```
3. Open the `esp32-nut` folder in Visual Studio Code. PlatformIO downloads the toolchain and the libraries.
4. Pick the environment of your board:
   - `esp32-s3-standard` (ESP32-S3);
   - `arduino-nano-esp32` (Arduino Nano ESP32);
   - `esp32-p4-eth` (ESP32-P4 v3.1 or later);
   - `esp32-p4-eth-v1` (ESP32-P4 before v3).
5. Connect the board and press **Upload**. The web interface is built into the firmware, so there is no separate file system image to upload.

For the Nano, enter download mode first (B1 to GND during reset) and upload the complete image: a regular Arduino DFU upload is not supported by this firmware.

## Updating the Firmware (OTA)

Once the board runs ESP32-NUT, you update it from the browser. The settings are kept.

### Find out about new releases

With **Board Settings → Firmware updates → Check for updates when the Web UI opens** on (the default), your browser asks GitHub for the latest release when you open the web interface, at most once every 6 hours, and the web interface shows a notice when a newer version exists (`Firmware vX.Y.Z is available. Open Firmware OTA to download it.`). The board itself never connects to the Internet for updates: the check works whenever the browser has Internet access, even if the board has none.

### Install from the Firmware OTA page

Open **Firmware OTA** in the sidebar. The page shows the **Installed** version, the **Latest release**, the time of the **Last check** and a **Check now** button. When a newer release exists:

- **Install vX.Y.Z** downloads the firmware of your board from the web installer site and uploads it to the board, in one click. The board restarts with the new version in about 30 seconds. If the download does not match the size of the release file, nothing is uploaded and the page points you to the download link.
- **Download** saves the `-ota.bin` of your board, to upload it yourself.

Pre-releases have only the download link.

### Upload a file

1. Download the zip of your board, or its `-ota.bin`, from the [releases](https://github.com/maverick1982/esp32-nut/releases) page.
2. On the **Firmware OTA** page, drag the file onto the upload area, or click it to choose the file. The page accepts the zip, the `-ota.bin` or the `firmware.bin` inside the zip.
3. Wait for the upload: the board restarts with the new version.

---

Next step: the [Initial Configuration](configuration.md).
