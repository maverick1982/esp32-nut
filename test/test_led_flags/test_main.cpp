#include <unity.h>
#include "UPSData.h"
#include "core/ups_led_flags.h"

void setUp(void) {}
void tearDown(void) {}

// The LED takes the UPS state from UPSData::statusFlags(), the same computation as the NUT status
// string: these tests cover the mapping to the LED bits and the battery percentage.

void test_the_ordinary_states(void) {
    UPSData d;
    d.set("ups.status.ac_present", "1");
    d.set("ups.status.charging", "1");
    d.set("battery.charge", "98");
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OL | LED_UPS_CHRG, ledFlagsFromUps(d));
    UPSData b;
    b.set("ups.status.ac_present", "0");
    b.set("ups.status.discharging", "1");
    b.set("ups.status.battery_low", "1");
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OB | LED_UPS_LB, ledFlagsFromUps(b));
    UPSData e;
    TEST_ASSERT_EQUAL_UINT8(0, ledFlagsFromUps(e));          // nothing known: no flag, the LED keeps its default look
}

// Every token the LED shows, and none of the others
void test_each_token_maps_to_its_led_bit(void) {
    UPSData d;
    d.set("ups.status.ac_present", "1");
    d.set("ups.status.overload", "1");
    d.set("ups.status.replace_battery", "1");
    d.set("ups.alarm", "Replace battery!");
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OL | LED_UPS_OVER | LED_UPS_RB | LED_UPS_ALARM, ledFlagsFromUps(d));

    UPSData others;
    others.set("ups.status.ac_present", "1");
    others.set("ups.status.cal", "1");
    others.set("ups.status.trim", "1");
    others.set("ups.status.boost", "1");
    others.set("ups.status.bypass", "1");
    others.set("ups.status.off", "1");
    others.set("ups.status.fsd", "1");
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OL, ledFlagsFromUps(others));
}

// ignorelb (US-158): the LED shows the LB NUT clients see, not the LB of the UPS
void test_ignorelb_decides_the_low_battery(void) {
    LowBatteryRule rule;
    rule.ignorelb = true;
    rule.charge_low = "40";

    UPSData d;
    d.set("ups.status.ac_present", "0");
    d.set("ups.status.discharging", "1");
    d.set("ups.status.battery_low", "1");
    d.set("battery.charge", "80");
    d.setLowBatteryRule(rule);
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OB, ledFlagsFromUps(d));

    d.set("ups.status.battery_low", "0");
    d.set("battery.charge", "30");
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OB | LED_UPS_LB, ledFlagsFromUps(d));
}

void test_percentage_is_read_the_way_main_used_to(void) {
    UPSData d;
    int pct = 0;
    ledFlagsFromUps(d, &pct);
    TEST_ASSERT_EQUAL_INT(-1, pct);                          // not reported
    d.set("battery.charge", "97");
    ledFlagsFromUps(d, &pct);
    TEST_ASSERT_EQUAL_INT(97, pct);
    d.set("battery.charge", "97.6");
    ledFlagsFromUps(d, &pct);
    TEST_ASSERT_EQUAL_INT(98, pct);                          // rounded, as getFloat + 0.5 did
    d.set("battery.charge", "0");
    ledFlagsFromUps(d, &pct);
    TEST_ASSERT_EQUAL_INT(0, pct);                           // 0 % is a value, not "unknown"
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_ordinary_states);
    RUN_TEST(test_each_token_maps_to_its_led_bit);
    RUN_TEST(test_ignorelb_decides_the_low_battery);
    RUN_TEST(test_percentage_is_read_the_way_main_used_to);
    return UNITY_END();
}
