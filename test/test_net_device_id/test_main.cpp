#include <unity.h>
#include <string>
#include "DeviceId.h"
#include "ServerHost.h"

// Device id of /api/system-status and of the MQTT client (US-168), and the host rule of
// the remote servers (syslog, NTP, MQTT broker)

void setUp(void) {}
void tearDown(void) {}

void test_device_id_uses_the_last_three_mac_bytes(void) {
    const uint8_t mac[6] = { 0x3C, 0x84, 0x27, 0xA1, 0xB2, 0xC3 };
    TEST_ASSERT_EQUAL_STRING("ESP32-S3-A1B2C3", formatDeviceId("ESP32-S3", mac).c_str());
}

void test_device_id_keeps_leading_zeros_in_upper_case(void) {
    const uint8_t mac[6] = { 0xFF, 0xFF, 0xFF, 0x01, 0x0a, 0x00 };
    TEST_ASSERT_EQUAL_STRING("ESP32-P4-010A00", formatDeviceId("ESP32-P4", mac).c_str());
}

static const uint8_t kSta[6] = { 0x3C, 0x84, 0x27, 0xD2, 0xF3, 0xB4 };
static const uint8_t kEth[6] = { 0x3C, 0x84, 0x27, 0xD2, 0xF3, 0xB7 };

void test_device_id_mac_is_the_station_one_on_a_board_with_wifi(void) {
    uint8_t out[6] = {};
    deviceIdMac(true, true, kSta, true, kEth, out);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(kSta, out, 6);
}

void test_device_id_mac_is_the_ethernet_one_on_a_board_without_wifi(void) {
    uint8_t out[6] = {};
    deviceIdMac(false, true, kSta, true, kEth, out);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(kEth, out, 6);
}

void test_device_id_mac_falls_back_to_the_other_readable_one(void) {
    uint8_t out[6] = {};
    deviceIdMac(true, false, kSta, true, kEth, out);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(kEth, out, 6);
    deviceIdMac(false, true, kSta, false, kEth, out);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(kSta, out, 6);
}

void test_device_id_mac_is_zero_only_without_any_reading(void) {
    const uint8_t zero[6] = {};
    uint8_t out[6] = { 1, 2, 3, 4, 5, 6 };
    deviceIdMac(true, false, kSta, false, kEth, out);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(zero, out, 6);
}

void test_server_host_accepts_names_and_addresses(void) {
    TEST_ASSERT_TRUE(validServerHost("192.168.1.10"));
    TEST_ASSERT_TRUE(validServerHost("rsyslog-01.home.lan"));
    TEST_ASSERT_TRUE(validServerHost("mqtt"));
    TEST_ASSERT_TRUE(validServerHost(String(std::string(63, 'a').c_str())));
}

void test_server_host_refuses_invalid_values(void) {
    TEST_ASSERT_FALSE(validServerHost(""));
    TEST_ASSERT_FALSE(validServerHost("host name"));
    TEST_ASSERT_FALSE(validServerHost("mqtt://host"));
    TEST_ASSERT_FALSE(validServerHost(".lan"));
    TEST_ASSERT_FALSE(validServerHost("-lan"));
    TEST_ASSERT_FALSE(validServerHost("host."));
    TEST_ASSERT_FALSE(validServerHost(String(std::string(64, 'a').c_str())));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_device_id_uses_the_last_three_mac_bytes);
    RUN_TEST(test_device_id_keeps_leading_zeros_in_upper_case);
    RUN_TEST(test_device_id_mac_is_the_station_one_on_a_board_with_wifi);
    RUN_TEST(test_device_id_mac_is_the_ethernet_one_on_a_board_without_wifi);
    RUN_TEST(test_device_id_mac_falls_back_to_the_other_readable_one);
    RUN_TEST(test_device_id_mac_is_zero_only_without_any_reading);
    RUN_TEST(test_server_host_accepts_names_and_addresses);
    RUN_TEST(test_server_host_refuses_invalid_values);
    return UNITY_END();
}
