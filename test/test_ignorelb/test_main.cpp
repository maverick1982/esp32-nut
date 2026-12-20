#include <unity.h>
#include "UPSData.h"

// ignorelb of the NUT Server tab (US-158, #159): the LB of the UPS is dropped and LB comes
// from battery.charge < battery.charge.low or battery.runtime < battery.runtime.low, as
// status_set_callback() / status_commit() of nut_repo/drivers/dstate.c

static UPSData d;

void setUp(void) { d = UPSData(); }
void tearDown(void) {}

static void onBattery() {
    d.set("ups.status.ac_present", "0");
    d.set("ups.status.discharging", "1");
}

static void onLine() {
    d.set("ups.status.ac_present", "1");
    d.set("ups.status.discharging", "0");
}

static LowBatteryRule rule(bool on, const char* charge_low = "", const char* charge = "",
                           const char* runtime_low = "", const char* runtime = "") {
    LowBatteryRule r;
    r.ignorelb = on;
    r.charge = charge;
    r.charge_low = charge_low;
    r.runtime = runtime;
    r.runtime_low = runtime_low;
    return r;
}

static String status() { return UPSData::computeUPSStatusString(d); }

// Flag off: a custom battery.charge.low changes nothing, the UPS LB stays as today
void test_flag_off_keeps_today(void) {
    onLine();
    d.set("battery.charge", "100");
    d.setLowBatteryRule(rule(false, "101"));
    TEST_ASSERT_EQUAL_STRING("OL", status().c_str());
    onBattery();
    d.set("ups.status.battery_low", "1");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
}

// Flag on with a pair: the UPS LB is dropped whatever its source
void test_ups_lb_dropped_for_every_source(void) {
    onBattery();
    d.set("battery.charge", "80");
    d.setLowBatteryRule(rule(true, "40"));
    d.set("ups.status.battery_low", "1");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
    d.set("ups.status.battery_low", "0");
    d.set("ups.status.remaining_time_limit_expired", "1");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
    d.set("ups.status.remaining_time_limit_expired", "0");
    d.set("ups.status.shutdown_imminent", "1");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
}

// battery.charge below the custom battery.charge.low
void test_lb_from_custom_charge_low(void) {
    onBattery();
    d.set("battery.charge", "35");
    d.setLowBatteryRule(rule(true, "40"));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
    d.set("battery.charge", "45");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
}

// The threshold of the UPS when there is no custom variable
void test_lb_from_ups_charge_low(void) {
    onBattery();
    d.set("battery.charge", "15");
    d.set("battery.charge.low", "20");
    d.setLowBatteryRule(rule(true));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
}

// battery.runtime below battery.runtime.low, without battery.charge
void test_lb_from_runtime(void) {
    onBattery();
    d.set("battery.runtime", "100");
    d.setLowBatteryRule(rule(true, "", "", "120"));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
    d.set("battery.runtime", "130");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
}

// The charge pair is complete but not low: the runtime pair is checked too, as dstate.c
void test_runtime_checked_after_charge(void) {
    onBattery();
    d.set("battery.charge", "80");
    d.set("battery.charge.low", "20");
    d.set("battery.runtime", "60");
    d.set("battery.runtime.low", "120");
    d.setLowBatteryRule(rule(true));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
}

// strtol integers: 39.6 is 39, below 40; 40.9 is 40, not below 40
void test_integer_comparison(void) {
    onBattery();
    d.setLowBatteryRule(rule(true, "40"));
    d.set("battery.charge", "39.6");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
    d.set("battery.charge", "40.9");
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", status().c_str());
}

// A custom battery.charge wins over the UPS value, as override.battery.charge
void test_custom_charge_wins(void) {
    onBattery();
    d.set("battery.charge", "90");
    d.setLowBatteryRule(rule(true, "40", "10"));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
}

// LB goes after the other tokens, ALARM stays first
void test_lb_appended_after_tokens(void) {
    onBattery();
    d.set("battery.charge", "30");
    d.set("ups.status.replace_battery", "1");
    d.setLowBatteryRule(rule(true, "40"));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG RB LB", status().c_str());
    d.set("ups.alarm", "Replace battery!");
    TEST_ASSERT_EQUAL_STRING("ALARM OB DISCHRG RB LB", status().c_str());
}

// Mustek of #159: estimated charge, no battery.charge.low nor battery.runtime. Without a
// pair the UPS LB is kept and the missing keys are reported
void test_no_pair_keeps_ups_lb(void) {
    onBattery();
    d.set("battery.charge", "52");
    d.set("battery.voltage", "11.70");
    d.set("ups.status.battery_low", "1");
    d.setLowBatteryRule(rule(true));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG LB", status().c_str());
    String missing;
    TEST_ASSERT_EQUAL(LowBatteryMethod::NONE, UPSData::lowBatteryMethod(d, &missing));
    TEST_ASSERT_EQUAL_STRING("battery.charge.low, battery.runtime, battery.runtime.low", missing.c_str());
}

// The pairs in use, and the names of the export
void test_method_and_names(void) {
    d.set("battery.charge", "80");
    d.set("battery.runtime", "600");
    TEST_ASSERT_EQUAL(LowBatteryMethod::NONE, UPSData::lowBatteryMethod(d));
    d.setLowBatteryRule(rule(true, "40"));
    TEST_ASSERT_EQUAL(LowBatteryMethod::CHARGE, UPSData::lowBatteryMethod(d));
    d.setLowBatteryRule(rule(true, "40", "", "300"));
    String missing = "x";
    TEST_ASSERT_EQUAL(LowBatteryMethod::CHARGE_AND_RUNTIME, UPSData::lowBatteryMethod(d, &missing));
    TEST_ASSERT_EQUAL_STRING("", missing.c_str());
    d.setLowBatteryRule(rule(true, "", "", "300"));
    TEST_ASSERT_EQUAL(LowBatteryMethod::RUNTIME, UPSData::lowBatteryMethod(d));
    TEST_ASSERT_EQUAL_STRING("none", lowBatteryMethodName(LowBatteryMethod::NONE));
    TEST_ASSERT_EQUAL_STRING("charge", lowBatteryMethodName(LowBatteryMethod::CHARGE));
    TEST_ASSERT_EQUAL_STRING("runtime", lowBatteryMethodName(LowBatteryMethod::RUNTIME));
    TEST_ASSERT_EQUAL_STRING("charge+runtime", lowBatteryMethodName(LowBatteryMethod::CHARGE_AND_RUNTIME));
}

// Only the computed LB: the status is "LB", not "Unknown"
void test_only_computed_lb(void) {
    d.set("battery.charge", "10");
    d.setLowBatteryRule(rule(true, "40"));
    TEST_ASSERT_EQUAL_STRING("LB", status().c_str());
}

// On mains with the threshold above the charge: OL LB (the demo on the Eaton)
void test_online_lb(void) {
    onLine();
    d.set("battery.charge", "100");
    d.setLowBatteryRule(rule(true, "101"));
    TEST_ASSERT_EQUAL_STRING("OL LB", status().c_str());
}

// statusFlags() applies the same rule: the UPS LB is dropped, LB comes from the comparison
// and is marked as such, since the string writes it after the other tokens
void test_flags_lb_from_the_rule(void) {
    onBattery();
    d.set("battery.charge", "80");
    d.set("ups.status.battery_low", "1");
    d.setLowBatteryRule(rule(true, "40"));
    UPSStatusFlags f = UPSData::statusFlags(d);
    TEST_ASSERT_FALSE(f.has(UPSStatusFlags::LB));
    TEST_ASSERT_TRUE(f.lb_from_rule);

    d.set("battery.charge", "30");
    f = UPSData::statusFlags(d);
    TEST_ASSERT_EQUAL_UINT16(UPSStatusFlags::OB | UPSStatusFlags::DISCHRG | UPSStatusFlags::LB, f.tokens);
    TEST_ASSERT_TRUE(f.lb_from_rule);

    // Without a pair to compare the UPS LB is kept, as the string does
    d = UPSData();
    onBattery();
    d.set("ups.status.battery_low", "1");
    d.setLowBatteryRule(rule(true));
    f = UPSData::statusFlags(d);
    TEST_ASSERT_TRUE(f.has(UPSStatusFlags::LB));
    TEST_ASSERT_FALSE(f.lb_from_rule);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_flags_lb_from_the_rule);
    RUN_TEST(test_flag_off_keeps_today);
    RUN_TEST(test_ups_lb_dropped_for_every_source);
    RUN_TEST(test_lb_from_custom_charge_low);
    RUN_TEST(test_lb_from_ups_charge_low);
    RUN_TEST(test_lb_from_runtime);
    RUN_TEST(test_runtime_checked_after_charge);
    RUN_TEST(test_integer_comparison);
    RUN_TEST(test_custom_charge_wins);
    RUN_TEST(test_lb_appended_after_tokens);
    RUN_TEST(test_no_pair_keeps_ups_lb);
    RUN_TEST(test_method_and_names);
    RUN_TEST(test_only_computed_lb);
    RUN_TEST(test_online_lb);
    return UNITY_END();
}
