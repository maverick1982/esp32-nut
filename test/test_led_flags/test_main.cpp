#include <unity.h>
#include "UPSData.h"
#include "core/ups_led_flags.h"

void setUp(void) {}
void tearDown(void) {}

// The LED reads the flags of the UPS data directly; UPSData::computeUPSStatusString() says the same in a
// String. These tests make the two agree for every combination of the flags, so a change of the status
// logic that the LED does not follow fails here.

// The state of one flag key: absent, "0" or "1"
static void put(UPSData& d, const char* key, int state) {
    if (state == 1) d.set(key, "0");
    else if (state == 2) d.set(key, "1");
}

static uint8_t fromString(const UPSData& d) {
    const String s = UPSData::computeUPSStatusString(d);
    return ledFlagsFromStatus(s.c_str());
}

static void expectSame(const UPSData& d) {
    TEST_ASSERT_EQUAL_UINT8(fromString(d), ledFlagsFromUps(d));
}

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

void test_each_flag_alone_agrees_with_the_string(void) {
    const char* keys[] = { "ups.status.ac_present", "ups.status.discharging", "ups.status.good", "ups.status.charging",
                           "ups.status.fully_charged", "ups.status.battery_low", "ups.status.remaining_time_limit_expired",
                           "ups.status.shutdown_imminent", "ups.status.overload", "ups.status.replace_battery",
                           "ups.status.no_battery", "ups.status.depleted", "ups.status.cal", "ups.status.bypass",
                           "ups.status.off", "ups.status.boost", "ups.status.trim", "ups.alarm" };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        for (int state = 0; state < 3; state++) {
            UPSData d;
            put(d, keys[i], state);
            expectSame(d);
        }
    }
}

void test_battery_charge_decides_charging_without_fully_charged(void) {
    const char* values[] = { "0", "1", "50", "99", "99.6", "100", "abc" };
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        UPSData d;
        d.set("ups.status.ac_present", "1");
        d.set("ups.status.charging", "1");
        d.set("battery.charge", values[i]);
        expectSame(d);
    }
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

// every combination of the flags the tokens OL, OB, CHRG, LB, OVER, RB and ALARM depend on
void test_every_combination_of_the_main_flags_agrees(void) {
    const char* tri[] = { "ups.status.ac_present", "ups.status.discharging", "ups.status.good", "ups.status.charging",
                          "ups.status.fully_charged" };                                        // absent, 0 or 1
    const char* bin[] = { "ups.status.battery_low", "ups.status.remaining_time_limit_expired", "ups.status.shutdown_imminent",
                          "ups.status.overload", "ups.status.replace_battery", "ups.status.no_battery" };   // absent or 1
    const char* charge[] = { nullptr, "0", "50", "100", "abc" };
    long checked = 0;
    for (int t = 0; t < 243; t++) {
        for (int b = 0; b < 64; b++) {
            for (size_t c = 0; c < 5; c++) {
                for (int alarm = 0; alarm < 2; alarm++) {
                    UPSData d;
                    int x = t;
                    for (int k = 0; k < 5; k++) { put(d, tri[k], x % 3); x /= 3; }
                    for (int k = 0; k < 6; k++) if (b & (1 << k)) d.set(bin[k], "1");
                    if (charge[c]) d.set("battery.charge", charge[c]);
                    if (alarm) d.set("ups.alarm", "Overload");
                    TEST_ASSERT_EQUAL_UINT8(fromString(d), ledFlagsFromUps(d));
                    checked++;
                }
            }
        }
    }
    TEST_ASSERT_EQUAL_INT(155520, checked);
}

// the other flags of the status string must not move the LED flags; a fixed sequence stands for "any combination"
void test_the_other_status_flags_do_not_change_the_led_flags(void) {
    const char* others[] = { "ups.status.depleted", "ups.status.awaitingpower", "ups.status.battvolthi", "ups.status.battvoltlo",
                             "ups.status.boost", "ups.status.bypass", "ups.status.bypassauto", "ups.status.bypassman",
                             "ups.status.cal", "ups.status.chargerfail", "ups.status.commfault", "ups.status.fanfail",
                             "ups.status.fsd", "ups.status.off", "ups.status.overheat", "ups.status.trim" };
    const char* main_keys[] = { "ups.status.ac_present", "ups.status.discharging", "ups.status.good", "ups.status.charging",
                                "ups.status.fully_charged", "ups.status.battery_low", "ups.status.overload",
                                "ups.status.replace_battery", "ups.status.no_battery", "ups.status.shutdown_imminent" };
    uint32_t x = 2463534242u;                                    // xorshift: the same sequence on every run
    for (int n = 0; n < 30000; n++) {
        UPSData d;
        for (size_t k = 0; k < sizeof(others) / sizeof(others[0]); k++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; put(d, others[k], (int)(x % 3)); }
        for (size_t k = 0; k < sizeof(main_keys) / sizeof(main_keys[0]); k++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; put(d, main_keys[k], (int)(x % 3)); }
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        if (x % 3 == 0) d.set("battery.charge", "60");
        else if (x % 3 == 1) d.set("battery.charge", "100");
        TEST_ASSERT_EQUAL_UINT8(fromString(d), ledFlagsFromUps(d));
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_ordinary_states);
    RUN_TEST(test_each_flag_alone_agrees_with_the_string);
    RUN_TEST(test_battery_charge_decides_charging_without_fully_charged);
    RUN_TEST(test_percentage_is_read_the_way_main_used_to);
    RUN_TEST(test_every_combination_of_the_main_flags_agrees);
    RUN_TEST(test_the_other_status_flags_do_not_change_the_led_flags);
    return UNITY_END();
}
