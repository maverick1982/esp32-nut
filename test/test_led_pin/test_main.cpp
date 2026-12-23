#include <unity.h>
#include <string.h>
#include "board/board_settings.h"
#include "board/led_pin.h"

// GPIO of the status LED chosen by the user (US-180, #225): the rules of the board profile,
// the LED configuration that follows and the conflicts with a W5500

// A profile without a user-settable LED pin
static const BoardConfig NO_LED_BOARD = {
    "no_led", "Board without a status LED", true, false,
    { EthType::NONE, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { true, 48, 0, {}, 0, {} },
    { -1, -1, false },
    { 1, { { "otg", "USB OTG", 0 } } },
    { "", "", false, 3, 0, NetworkMode::WIFI },
};

static EthSpiSettings w5500(int8_t sck, int8_t rst, bool enabled = true) {
    EthSpiSettings s = { enabled, sck, 11, 13, 10, 9, rst };
    return s;
}

static void assertRefused(int pin, const char* message) {
    LedPinCheck check;
    TEST_ASSERT_FALSE_MESSAGE(checkLedPin(board(), pin, check), message);
    TEST_ASSERT_FALSE(check.ok);
    TEST_ASSERT_EQUAL_STRING(message, check.message);
}

void setUp(void) {}
void tearDown(void) {}

void test_reserved_gpios_are_refused_with_the_reason(void) {
    assertRefused(19, "GPIO 19 cannot be used for the status LED: USB port of the UPS");
    assertRefused(20, "GPIO 20 cannot be used for the status LED: USB port of the UPS");
    assertRefused(22, "GPIO 22 cannot be used for the status LED: not present on the ESP32-S3");
    assertRefused(25, "GPIO 25 cannot be used for the status LED: not present on the ESP32-S3");
    assertRefused(26, "GPIO 26 cannot be used for the status LED: flash and PSRAM");
    // The LED pin of the older Atom Lite, an ESP32 (#225)
    assertRefused(27, "GPIO 27 cannot be used for the status LED: flash and PSRAM");
    assertRefused(32, "GPIO 32 cannot be used for the status LED: flash and PSRAM");
    assertRefused(43, "GPIO 43 cannot be used for the status LED: serial console");
    assertRefused(44, "GPIO 44 cannot be used for the status LED: serial console");
}

void test_gpios_the_chip_does_not_have_are_refused(void) {
    assertRefused(49, "GPIO 49 does not exist on this board");
    assertRefused(-1, "GPIO -1 does not exist on this board");
    assertRefused(300, "GPIO 300 does not exist on this board");
}

void test_free_gpios_are_allowed_without_a_warning(void) {
    const int pins[] = { 1, 21, 38, 47, 48 };
    for (int pin : pins) {
        LedPinCheck check;
        TEST_ASSERT_TRUE(checkLedPin(board(), pin, check));
        TEST_ASSERT_EQUAL_STRING("", check.message);
        TEST_ASSERT_NULL(ledPinCaution(board(), pin));
        TEST_ASSERT_FALSE(isStrappingGpio(board(), pin));
    }
}

void test_octal_psram_gpios_are_allowed_with_a_warning(void) {
    const int pins[] = { 33, 35, 37 };  // 35: M5Stack AtomS3 Lite
    for (int pin : pins) {
        LedPinCheck check;
        TEST_ASSERT_TRUE(checkLedPin(board(), pin, check));
        const ReservedGpio* caution = ledPinCaution(board(), pin);
        TEST_ASSERT_NOT_NULL(caution);
        TEST_ASSERT_EQUAL_STRING("octal PSRAM", caution->reason);
    }
}

void test_strapping_gpios_are_allowed(void) {
    const int pins[] = { 0, 3, 45, 46 };
    for (int pin : pins) {
        LedPinCheck check;
        TEST_ASSERT_TRUE(checkLedPin(board(), pin, check));
        TEST_ASSERT_TRUE(isStrappingGpio(board(), pin));
    }
}

void test_the_w5500_still_cannot_use_the_octal_psram_gpios(void) {
    EthPinCheck check;
    TEST_ASSERT_FALSE(checkEthSpiSettings(board(), w5500(35, 14), check));
    TEST_ASSERT_EQUAL_STRING("GPIO 35 cannot be used for SCK: octal PSRAM", check.message);
}

void test_a_board_without_the_setting_keeps_its_own_value(void) {
    LedPinCheck check;
    TEST_ASSERT_FALSE(checkLedPin(NO_LED_BOARD, 35, check));
    TEST_ASSERT_EQUAL_STRING("The status LED pin cannot be changed on this board", check.message);
    TEST_ASSERT_TRUE(checkLedPin(NO_LED_BOARD, -1, check));
    TEST_ASSERT_EQUAL_INT8(-1, boardWithLedPin(NO_LED_BOARD, -1).led.pin);
}

void test_the_power_pin_belongs_to_the_default_pin_only(void) {
    TEST_ASSERT_EQUAL_INT8(48, boardWithLedPin(board(), 48).led.pin);
    TEST_ASSERT_EQUAL_INT8(38, boardWithLedPin(board(), 48).led.power_pin);
    TEST_ASSERT_EQUAL_INT8(35, boardWithLedPin(board(), 35).led.pin);
    TEST_ASSERT_EQUAL_INT8(-1, boardWithLedPin(board(), 35).led.power_pin);
    // GPIO 38 can carry the data of a LED
    TEST_ASSERT_EQUAL_INT8(38, boardWithLedPin(board(), 38).led.pin);
    TEST_ASSERT_EQUAL_INT8(-1, boardWithLedPin(board(), 38).led.power_pin);
    TEST_ASSERT_EQUAL_STRING(board().name, boardWithLedPin(board(), 35).name);
}

void test_led_and_w5500_together(void) {
    // LED on 35 and W5500 on 48: both work
    TEST_ASSERT_TRUE(hasLed(boardWithEthSpi(boardWithLedPin(board(), 35), w5500(48, 38))));
    TEST_ASSERT_EQUAL_INT8(-1, ledPinEthConflict(board(), 35, w5500(48, 38)));
    // Same GPIO: the LED is not started
    TEST_ASSERT_FALSE(hasLed(boardWithEthSpi(boardWithLedPin(board(), 21), w5500(21, 14))));
    TEST_ASSERT_EQUAL_INT8(21, ledPinEthConflict(board(), 21, w5500(21, 14)));
    // Back to the default pin: its power pin counts too
    TEST_ASSERT_EQUAL_INT8(38, ledPinEthConflict(board(), 48, w5500(12, 38)));
    // A module that is off takes nothing
    TEST_ASSERT_EQUAL_INT8(-1, ledPinEthConflict(board(), 48, w5500(48, 38, false)));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_reserved_gpios_are_refused_with_the_reason);
    RUN_TEST(test_gpios_the_chip_does_not_have_are_refused);
    RUN_TEST(test_free_gpios_are_allowed_without_a_warning);
    RUN_TEST(test_octal_psram_gpios_are_allowed_with_a_warning);
    RUN_TEST(test_strapping_gpios_are_allowed);
    RUN_TEST(test_the_w5500_still_cannot_use_the_octal_psram_gpios);
    RUN_TEST(test_a_board_without_the_setting_keeps_its_own_value);
    RUN_TEST(test_the_power_pin_belongs_to_the_default_pin_only);
    RUN_TEST(test_led_and_w5500_together);
    return UNITY_END();
}
