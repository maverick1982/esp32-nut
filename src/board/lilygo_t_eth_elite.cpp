#include "board/board.h"

// LilyGO T-ETH-Elite (ESP32-S3-WROOM-1 N16R8, W5500 on board, optional PoE module).
// The W5500 uses GPIO 48 (SCK), 21 (MOSI), 47 (MISO), 45 (CS) and 14 (INT), no reset pin
// (LilyGO-T-ETH-Series examples/*/utilities.h, LILYGO_T_ETH_ELITE_ESP32S3). GPIO 48 is the
// DevKit's NeoPixel, so this profile has no status LED (the board's plain LED on GPIO 38
// is not addressable). Enter the W5500 pins in the Network tab, as for any S3 + W5500.
// The UPS goes on the USB-C port (native USB, GPIO 19/20); with PoE power, set the
// board's OTG SW switch to ON so the port supplies 5 V to the UPS.
static const BoardConfig LILYGO_T_ETH_ELITE = {
    "lilygo_t_eth_elite",
    "LilyGO T-ETH-Elite (ESP32-S3)",
    true,   // has_wifi
    false,  // has_ethernet: the W5500 is set up in the Network tab (US-126)
    { EthType::NONE, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { true, 48, 5,
      { { 19, 20, "USB port of the UPS" },
        { 22, 25, "not present on the ESP32-S3" },
        { 26, 32, "flash and PSRAM" },
        { 33, 37, "octal PSRAM" },
        { 43, 44, "serial console" } },
      4, { 0, 3, 45, 46 } },
    { -1, -1 },  // no addressable status LED
    { 1, { { "otg", "USB OTG", 0 } } },  // single USB OTG peripheral
    { "NUT_ESP32_Config", "12345678", false, 3, 0, NetworkMode::WIFI },
};

const BoardConfig& board() {
    return LILYGO_T_ETH_ELITE;
}
