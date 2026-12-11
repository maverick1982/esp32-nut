#include "board/board.h"

// ESP32-P4 boards with an IP101 Ethernet port and an ESP32-C6 Wi-Fi coprocessor wired the same
// way (ADR 0016), checked on the schematics: Waveshare ESP32-P4-NANO, ESP32-P4-WIFI6-POE-ETH,
// ESP32-P4-WIFI6-DEV-KIT (Rev1.1 and Rev1.2), Espressif ESP32-P4-Function-EV-Board (v1.4 and
// v1.5.2). Ethernet as the Espressif reference design and the ESP32-P4-ETH: IP101 PHY at
// address 1, MDC 31, MDIO 52, PHY reset 51, 50 MHz RMII clock in on GPIO 50. The UPS goes on
// the USB 2.0 High-Speed port (the Type-A socket of the NANO). No status LED.
// ESP32-C6 on SDIO 4-bit: CLK 18, CMD 19, D0-D3 14-17, reset 54 (C6 CHIP_PU), the pins of
// Waveshare's ESP32-P4-NANO demo (ESP-IDF/08_eth2ap/sdkconfig) and of the esp32p4 variant of
// the Arduino core. The TF card slot (GPIO 39-44) is a different SDIO bus.
static const BoardConfig ESP32P4_ETH_WIFI = {
    "esp32p4_eth_wifi",
    "ESP32-P4 Ethernet + Wi-Fi (ESP32-C6)",
    true,   // has_wifi: through the coprocessor, once it answered at boot (withRuntimeWifi(), ADR 0016)
    true,   // has_ethernet
    { EthType::RMII, EthPhy::IP101, 1, 31, 52, 50, 51, -1, -1, -1, -1, -1, -1 },
    { false, 0, 0, {}, 0, {} },  // no W5500: the board has its own Ethernet port
    { -1, -1 },  // no status LED
    { 1, { { "hs", "USB High-Speed", 0 } } },  // 0 = ESP-IDF default, the High-Speed port
    { "NUT_ESP32_Config", "12345678", false, 3, 0, NetworkMode::ETHERNET },
    { true, 18, 19, 14, 15, 16, 17, 54 },  // ESP32-C6 on SDIO (ADR 0016)
};

const BoardConfig& board() {
    return ESP32P4_ETH_WIFI;
}
