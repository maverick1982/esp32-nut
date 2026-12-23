#ifndef LED_PIN_H
#define LED_PIN_H

#include <stdint.h>
#include <stdio.h>
#include "board/board.h"
#include "board/eth_spi_settings.h"

/**
 * @brief GPIO of the status LED chosen by the user (US-180, issue #225).
 *
 * Pure logic, so it runs in the native unit tests. One image runs on many ESP32-S3 boards
 * and each has its LED on its own GPIO, so the data pin is a user setting where the board
 * profile says so (LedConfig::user_pin). PDR 0002 D4 allows it because the GPIOs the board
 * reserves are refused, and any other wrong pin only leaves the LED off. The firmware has
 * no list of boards (PDR 0002 D7): the known pins are in the README.
 */
struct LedPinCheck {
    bool ok;
    char message[96];  // why the GPIO is refused, for the web UI and the API (400)
};

// The reserved range the pin is in, nullptr when it is in none
inline const ReservedGpio* reservedGpio(const BoardConfig& b, int pin) {
    for (uint8_t i = 0; i < b.spi_eth.reserved_count && i < 6; i++) {
        const ReservedGpio& r = b.spi_eth.reserved[i];
        if (pin >= r.first && pin <= r.last) return &r;
    }
    return nullptr;
}

// Checks the GPIO against the profile only; the pins of a W5500 are in ledPinEthConflict().
// The pin of the profile is always valid, also when it is -1 (no LED)
inline bool checkLedPin(const BoardConfig& b, int pin, LedPinCheck& out) {
    out.ok = false;
    out.message[0] = '\0';
    if (pin != b.led.pin) {
        if (!b.led.user_pin) {
            snprintf(out.message, sizeof(out.message), "The status LED pin cannot be changed on this board");
            return false;
        }
        if (pin < 0 || pin > b.spi_eth.gpio_max) {
            snprintf(out.message, sizeof(out.message), "GPIO %d does not exist on this board", pin);
            return false;
        }
        const ReservedGpio* r = reservedGpio(b, pin);
        if (r && !r->led_allowed) {
            snprintf(out.message, sizeof(out.message), "GPIO %d cannot be used for the status LED: %s", pin,
                     r->reason);
            return false;
        }
    }
    out.ok = true;
    return true;
}

// The range that makes an allowed GPIO worth a warning (it is in use on some modules),
// nullptr when there is none. The strapping pins have isStrappingGpio()
inline const ReservedGpio* ledPinCaution(const BoardConfig& b, int pin) {
    const ReservedGpio* r = reservedGpio(b, pin);
    return r && r->led_allowed ? r : nullptr;
}

// The profile with the status LED on the chosen GPIO. The power pin belongs to the LED of
// the profile: with another data pin it is not driven, on another board it may be wired to
// anything. Pass the result to boardWithEthSpi() to get the profile in use
inline BoardConfig boardWithLedPin(const BoardConfig& b, int8_t pin) {
    BoardConfig chosen = b;
    if (pin != b.led.pin) {
        chosen.led.pin = pin;
        chosen.led.power_pin = -1;
    }
    return chosen;
}

// The first pin of the LED (data, or power with the default pin) that an enabled W5500
// uses, -1 when there is none
inline int8_t ledPinEthConflict(const BoardConfig& b, int8_t pin, const EthSpiSettings& eth) {
    return ethSpiLedConflict(boardWithLedPin(b, pin), eth);
}

#endif // LED_PIN_H
