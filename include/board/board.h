#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

/**
 * @brief Board profile: pins, capabilities and initial settings of one board (ADR 0010 §3).
 *
 * Plain data, compiled into the image: each PlatformIO environment builds exactly one
 * src/board/<board>.cpp (build_src_filter), so the code that uses a pin or a capability
 * asks board() instead of testing the target with #if. Pins whose wrong value would cut
 * the network are fixed here; what a user can safely get wrong is a setting whose
 * initial value comes from `defaults` (PDR 0002 D4). A pin of -1 means "not present".
 */

enum class EthType : uint8_t { NONE, RMII, SPI };

// PHY chip of the Ethernet port (EthConfig::phy_type). Board data only: the Ethernet
// adapter of the net module maps it to the platform driver (US-092)
namespace EthPhy {
static const uint8_t NONE = 0;
static const uint8_t IP101 = 1;
static const uint8_t W5500 = 2;  // SPI module, pins set by the user (US-126)
}

// Network mode offered when a board has both links (PDR 0002 D3)
enum class NetworkMode : uint8_t { WIFI, ETHERNET, AUTO };

struct EthConfig {
    EthType type;
    uint8_t phy_type;   // EthPhy::*, meaningful only with RMII/SPI
    int8_t phy_addr;
    // RMII management and clock
    int8_t mdc;
    int8_t mdio;
    int8_t clk;
    int8_t power;
    // SPI module
    int8_t cs;
    int8_t irq;
    int8_t sck;
    int8_t miso;
    int8_t mosi;
    int8_t rst;   // hardware reset of the SPI module, -1 = none (US-126)
};

// A range of GPIOs (first..last, inclusive) the user cannot give to an SPI Ethernet module
struct ReservedGpio {
    uint8_t first;
    uint8_t last;
    const char* reason;  // shown in the error message of the web UI
};

// What the board can give to a W5500 wired by the user (US-126). The pins are a user
// setting, not profile data: PDR 0002 D4 allows it because the reserved GPIOs below can
// never be chosen and a module that does not answer falls back to Wi-Fi or the AP.
struct SpiEthOption {
    bool available;            // the web UI offers the W5500 section
    uint8_t gpio_max;          // highest GPIO of the chip
    uint8_t reserved_count;
    ReservedGpio reserved[6];  // flash, PSRAM, USB, console...
    uint8_t strapping_count;
    uint8_t strapping[4];      // allowed, with a warning in the web UI
};

struct LedConfig {
    int8_t pin;        // addressable status LED (NeoPixel)
    int8_t power_pin;  // driven high before the LED is used
};

// One USB host port the UPS can be attached to
struct UsbPort {
    const char* id;           // stable id for the settings and the API ("otg", "hs", "fs")
    const char* label;        // shown in the web UI
    uint32_t peripheral_map;  // usb_host_config_t::peripheral_map, 0 = ESP-IDF default
};

// Two entries are enough for the S3 (one port) and the P4 (High-Speed, Full-Speed)
struct UsbConfig {
    uint8_t port_count;
    UsbPort ports[2];
};

// Wi-Fi coprocessor on SDIO (ADR 0016): an ESP32-C6 running the ESP-Hosted slave firmware,
// the radio of P4 boards. Fixed in the profile (PDR 0002 D4): wrong pins cost the Wi-Fi.
// present false on boards whose radio is in the chip (ESP32-S3) and on boards without one
struct WifiCoprocessor {
    bool present;
    int8_t clk;
    int8_t cmd;
    int8_t d0;
    int8_t d1;
    int8_t d2;
    int8_t d3;
    int8_t reset;  // reset of the coprocessor, driven by the host
};

struct BoardDefaults {
    const char* ap_ssid;
    const char* ap_password;
    bool led_enabled;
    uint8_t led_level;   // 1-5, see board_settings.h (US-094)
    uint8_t usb_port;    // index in usb.ports
    NetworkMode network_mode;
};

struct BoardConfig {
    const char* name;   // stable profile id: profile file, PlatformIO environment, logs
    const char* label;  // readable board name for the web UI (US-094)
    bool has_wifi;
    bool has_ethernet;
    EthConfig eth;
    SpiEthOption spi_eth;  // US-126
    LedConfig led;
    UsbConfig usb;
    BoardDefaults defaults;
    WifiCoprocessor wifi_coprocessor;  // ADR 0016
};

// The profile of the board this image was built for
const BoardConfig& board();

// The profile with the capabilities found at boot (ADR 0010 section 3, ADR 0016 section 2):
// the same as b, except that has_wifi of a board with a Wi-Fi coprocessor is true only once
// the coprocessor answered. setup() builds it once and passes it to the code that offers
// Wi-Fi (the network plan, the network manager, the Wi-Fi routes and pages)
inline BoardConfig withRuntimeWifi(const BoardConfig& b, bool coprocessor_answered) {
    BoardConfig runtime = b;
    runtime.has_wifi = b.has_wifi && (!b.wifi_coprocessor.present || coprocessor_answered);
    return runtime;
}

#endif // BOARD_H
