#include <unity.h>
#include <string.h>
#include "UpsEventLog.h"

// US-130: WARN event lines when the UPS goes on battery, reports low battery and comes
// back on line, from the OB and LB words of ups.status

void setUp(void) {}
void tearDown(void) {}

static const uint8_t NONE = 0;
static const uint8_t ON_BATTERY = UpsEventLog::ON_BATTERY;
static const uint8_t LOW_BATTERY = UpsEventLog::LOW_BATTERY;
static const uint8_t POWER_RESTORED = UpsEventLog::POWER_RESTORED;

static UpsStatusSample sample() {
    UpsStatusSample s;
    return s;
}

void test_start_on_line_writes_nothing(void) {
    UpsEventLog l;
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL", 0));
    for (uint32_t t = 1000; t < 60000; t += 1000) {
        TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG", t));
    }
}

void test_outage_with_duration(void) {
    UpsEventLog l;
    l.update("OL", 0);
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY, l.update("OB DISCHRG", 10000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OB DISCHRG", 11000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OB DISCHRG", 100000));
    TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL CHRG", 202000));
    TEST_ASSERT_TRUE(l.outageStartSeen());
    TEST_ASSERT_EQUAL_UINT32(192000, l.outageMs(202000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG", 203000));
}

void test_low_battery_once_while_it_stays(void) {
    UpsEventLog l;
    l.update("OL", 0);
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY, l.update("OB DISCHRG", 1000));
    TEST_ASSERT_EQUAL_UINT8(LOW_BATTERY, l.update("OB DISCHRG LB", 2000));
    for (uint32_t t = 3000; t < 30000; t += 1000) {
        TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OB DISCHRG LB", t));
    }
}

void test_low_battery_again_after_it_clears(void) {
    UpsEventLog l;
    l.update("OB DISCHRG", 0);
    TEST_ASSERT_EQUAL_UINT8(LOW_BATTERY, l.update("OB LB", 1000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OB", 2000));
    TEST_ASSERT_EQUAL_UINT8(LOW_BATTERY, l.update("OB LB", 3000));
}

void test_on_battery_and_low_battery_together(void) {
    UpsEventLog l;
    l.update("OL", 0);
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY | LOW_BATTERY, l.update("OB LB", 1000));
}

void test_power_restored_with_low_battery_clearing(void) {
    UpsEventLog l;
    l.update("OL", 0);
    l.update("OB LB", 1000);
    TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL CHRG", 5000));
}

void test_start_on_battery(void) {
    UpsEventLog l;
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY, l.update("OB DISCHRG", 5000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OB DISCHRG", 6000));
    TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL CHRG", 60000));
    TEST_ASSERT_FALSE(l.outageStartSeen());
}

void test_start_on_battery_low(void) {
    UpsEventLog l;
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY | LOW_BATTERY, l.update("OB DISCHRG LB", 0));
}

void test_start_on_line_with_low_battery_writes_nothing(void) {
    UpsEventLog l;
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG LB", 0));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG LB", 1000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG", 2000));
}

void test_three_outages_in_a_row(void) {
    UpsEventLog l;
    l.update("OL", 0);
    uint32_t t = 1000;
    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_UINT8(ON_BATTERY, l.update("OB DISCHRG", t));
        TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL", t + 3000));
        TEST_ASSERT_TRUE(l.outageStartSeen());
        TEST_ASSERT_EQUAL_UINT32(3000, l.outageMs(t + 3000));
        t += 10000;
    }
}

void test_reset_on_battery_then_reconnected_on_battery(void) {
    UpsEventLog l;
    l.update("OL", 0);
    l.update("OB DISCHRG", 1000);
    l.reset();
    TEST_ASSERT_EQUAL_UINT8(ON_BATTERY, l.update("OB DISCHRG", 20000));
    TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL", 30000));
    TEST_ASSERT_FALSE(l.outageStartSeen());
}

void test_reset_then_reconnected_on_line(void) {
    UpsEventLog l;
    l.update("OL", 0);
    l.update("OB DISCHRG", 1000);
    l.reset();
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG", 20000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OL CHRG", 21000));
}

void test_empty_or_missing_status_writes_nothing(void) {
    UpsEventLog l;
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("", 0));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update(nullptr, 1000));
    TEST_ASSERT_EQUAL_UINT8(NONE, l.update("OBX LBX", 2000));
}

void test_duration_across_millis_wrap(void) {
    UpsEventLog l;
    l.update("OL", 0xFFFFF000UL);
    l.update("OB", 0xFFFFF000UL);
    TEST_ASSERT_EQUAL_UINT8(POWER_RESTORED, l.update("OL", 0x00010000UL));
    TEST_ASSERT_EQUAL_UINT32(0x11000UL, l.outageMs(0x00010000UL));
}

void test_format_on_battery_full(void) {
    UpsStatusSample s = sample();
    s.hasInV = true;     s.inV = 0.0f;
    s.hasCharge = true;  s.charge = 100.0f;
    s.hasRuntime = true; s.runtime = 2520.0f;
    s.hasLoad = true;    s.load = 18.0f;
    s.hasOutV = true;    s.outV = 230.0f;
    char line[160];
    size_t n = UpsEventLog::formatOnBattery(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] On battery: input 0 V, charge 100%, runtime 42 min", line);
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
}

void test_format_on_battery_without_fields(void) {
    char line[160];
    UpsEventLog::formatOnBattery(sample(), line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] On battery", line);
}

void test_format_on_battery_only_served_fields(void) {
    UpsStatusSample s = sample();
    s.hasCharge = true;  s.charge = 99.6f;
    s.hasRuntime = true; s.runtime = 3840.0f;
    char line[160];
    UpsEventLog::formatOnBattery(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] On battery: charge 100%, runtime 64 min", line);
    TEST_ASSERT_NULL(strstr(line, "--"));
}

void test_format_low_battery(void) {
    UpsStatusSample s = sample();
    s.hasInV = true;     s.inV = 0.0f;
    s.hasCharge = true;  s.charge = 20.0f;
    s.hasRuntime = true; s.runtime = 180.0f;
    char line[160];
    UpsEventLog::formatLowBattery(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Low battery: charge 20%, runtime 3 min", line);
}

void test_format_low_battery_without_fields(void) {
    char line[160];
    UpsEventLog::formatLowBattery(sample(), line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Low battery", line);
}

void test_format_power_restored_with_duration(void) {
    UpsStatusSample s = sample();
    s.hasCharge = true; s.charge = 91.0f;
    char line[160];
    UpsEventLog::formatPowerRestored(s, true, 192000, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Power restored after 3 min 12 s, charge 91%", line);
}

void test_format_power_restored_without_start(void) {
    UpsStatusSample s = sample();
    s.hasCharge = true; s.charge = 91.0f;
    char line[160];
    UpsEventLog::formatPowerRestored(s, false, 192000, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Power restored, charge 91%", line);
}

void test_format_power_restored_without_charge(void) {
    char line[160];
    UpsEventLog::formatPowerRestored(sample(), true, 45999, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Power restored after 45 s", line);
}

void test_format_power_restored_hours(void) {
    char line[160];
    UpsEventLog::formatPowerRestored(sample(), true, 3605000, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Power restored after 1 h 0 min 5 s", line);
    UpsEventLog::formatPowerRestored(sample(), true, 3912000, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] Power restored after 1 h 5 min 12 s", line);
}

void test_format_truncates_short_buffer(void) {
    UpsStatusSample s = sample();
    s.hasCharge = true; s.charge = 91.0f;
    char line[16];
    memset(line, 'x', sizeof(line));
    size_t n = UpsEventLog::formatPowerRestored(s, true, 192000, line, sizeof(line));
    TEST_ASSERT_TRUE(n < sizeof(line));
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
    TEST_ASSERT_EQUAL_STRING_LEN("[UPS] Power res", line, 15);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_start_on_line_writes_nothing);
    RUN_TEST(test_outage_with_duration);
    RUN_TEST(test_low_battery_once_while_it_stays);
    RUN_TEST(test_low_battery_again_after_it_clears);
    RUN_TEST(test_on_battery_and_low_battery_together);
    RUN_TEST(test_power_restored_with_low_battery_clearing);
    RUN_TEST(test_start_on_battery);
    RUN_TEST(test_start_on_battery_low);
    RUN_TEST(test_start_on_line_with_low_battery_writes_nothing);
    RUN_TEST(test_three_outages_in_a_row);
    RUN_TEST(test_reset_on_battery_then_reconnected_on_battery);
    RUN_TEST(test_reset_then_reconnected_on_line);
    RUN_TEST(test_empty_or_missing_status_writes_nothing);
    RUN_TEST(test_duration_across_millis_wrap);
    RUN_TEST(test_format_on_battery_full);
    RUN_TEST(test_format_on_battery_without_fields);
    RUN_TEST(test_format_on_battery_only_served_fields);
    RUN_TEST(test_format_low_battery);
    RUN_TEST(test_format_low_battery_without_fields);
    RUN_TEST(test_format_power_restored_with_duration);
    RUN_TEST(test_format_power_restored_without_start);
    RUN_TEST(test_format_power_restored_without_charge);
    RUN_TEST(test_format_power_restored_hours);
    RUN_TEST(test_format_truncates_short_buffer);
    return UNITY_END();
}
