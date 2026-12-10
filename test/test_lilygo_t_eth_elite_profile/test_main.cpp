#include <unity.h>
#include "board/board.h"
#include "board/eth_spi_settings.h"

void setUp(void) {}
void tearDown(void) {}

// W5500 wiring of the LilyGO T-ETH-Elite, from LilyGO's utilities.h
// (LILYGO_T_ETH_ELITE_ESP32S3): SCK 48, MOSI 21, MISO 47, CS 45, INT 14, no reset pin
static EthSpiSettings elite() {
    EthSpiSettings s = { true, 48, 21, 47, 45, 14, -1 };
    return s;
}

void test_identity_usb_and_led(void) {
    TEST_ASSERT_EQUAL_STRING("lilygo_t_eth_elite", board().name);
    TEST_ASSERT_EQUAL_STRING("LilyGO T-ETH-Elite (ESP32-S3)", board().label);
    TEST_ASSERT_TRUE(board().has_wifi);
    TEST_ASSERT_FALSE(board().has_ethernet);
    TEST_ASSERT_EQUAL_INT8(-1, board().led.pin);
    TEST_ASSERT_EQUAL_INT8(-1, board().led.power_pin);
    TEST_ASSERT_EQUAL_UINT8(1, board().usb.port_count);
    TEST_ASSERT_EQUAL_STRING("otg", board().usb.ports[0].id);
    TEST_ASSERT_FALSE(board().defaults.led_enabled);
}

void test_onboard_w5500_pins_are_valid_with_a_strapping_warning(void) {
    EthPinCheck check;
    TEST_ASSERT_TRUE(checkEthSpiSettings(board(), elite(), check));
    TEST_ASSERT_TRUE(check.ok);
    int8_t warn[ETH_SPI_PIN_COUNT];
    TEST_ASSERT_EQUAL_UINT8(1, strappingWarnings(board(), elite(), warn));
    TEST_ASSERT_EQUAL_INT8(45, warn[0]);
}

void test_usb_and_flash_pins_stay_refused(void) {
    EthSpiSettings s = elite();
    s.sck = 19;
    EthPinCheck check;
    TEST_ASSERT_FALSE(checkEthSpiSettings(board(), s, check));
    s = elite();
    s.mosi = 33;
    TEST_ASSERT_FALSE(checkEthSpiSettings(board(), s, check));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_identity_usb_and_led);
    RUN_TEST(test_onboard_w5500_pins_are_valid_with_a_strapping_warning);
    RUN_TEST(test_usb_and_flash_pins_stay_refused);
    return UNITY_END();
}
