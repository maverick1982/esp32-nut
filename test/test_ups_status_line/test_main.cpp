#include <unity.h>
#include <string.h>
#include "UpsStatusLine.h"

// US-129: the [UPS] status line is written when something changes, plus a reminder
// every 15 minutes, with only the fields the UPS serves (issue #100)

void setUp(void) {}
void tearDown(void) {}

static const uint32_t MIN = 60UL * 1000UL;

static UpsStatusSample sample(const char* status) {
    UpsStatusSample s;
    strncpy(s.status, status, sizeof(s.status) - 1);
    s.status[sizeof(s.status) - 1] = '\0';
    return s;
}

static UpsStatusSample stable() {
    UpsStatusSample s = sample("OL CHRG");
    s.hasCharge = true;  s.charge = 100.0f;
    s.hasRuntime = true; s.runtime = 2520.0f;
    s.hasLoad = true;    s.load = 18.0f;
    s.hasInV = true;     s.inV = 230.0f;
    s.hasOutV = true;    s.outV = 230.0f;
    return s;
}

// Writes the first line at time 0 and returns the tracker ready for the next sample
static UpsStatusLine afterFirstLine(const UpsStatusSample& s) {
    UpsStatusLine l;
    TEST_ASSERT_TRUE(l.due(s, 0));
    l.written(s, 0);
    return l;
}

void test_first_sample_is_due(void) {
    UpsStatusLine l;
    TEST_ASSERT_TRUE(l.due(stable(), 12345));
}

void test_unchanged_for_15_minutes_writes_one_line(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    for (uint32_t t = 1000; t < 15 * MIN; t += 1000) {
        TEST_ASSERT_FALSE(l.due(s, t));
    }
    TEST_ASSERT_FALSE(l.due(s, 15 * MIN - 1));
}

void test_reminder_after_15_minutes(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    TEST_ASSERT_TRUE(l.due(s, 15 * MIN));
    l.written(s, 15 * MIN);
    TEST_ASSERT_FALSE(l.due(s, 16 * MIN));
    TEST_ASSERT_TRUE(l.due(s, 30 * MIN));
}

void test_status_change_is_due(void) {
    UpsStatusLine l = afterFirstLine(sample("OL"));
    TEST_ASSERT_TRUE(l.due(sample("OL CHRG"), 1000));
    TEST_ASSERT_TRUE(l.due(sample("OB DISCHRG"), 1000));
}

void test_charge_down_one_point_is_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.charge = 99.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_charge_up_one_point_is_due(void) {
    UpsStatusSample s = stable();
    s.charge = 80.0f;
    UpsStatusLine l = afterFirstLine(s);
    s.charge = 81.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_charge_change_under_one_point_is_not_due(void) {
    UpsStatusSample s = stable();
    s.charge = 99.6f;
    UpsStatusLine l = afterFirstLine(s);
    s.charge = 99.0f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
}

void test_charge_drift_compares_with_last_written_line(void) {
    UpsStatusSample s = stable();
    s.charge = 90.0f;
    UpsStatusLine l = afterFirstLine(s);
    s.charge = 89.5f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
    s.charge = 89.0f;
    TEST_ASSERT_TRUE(l.due(s, 2000));
}

void test_input_voltage_plus_4_is_not_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.inV = 234.0f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
}

void test_input_voltage_plus_5_is_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.inV = 235.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_input_voltage_minus_5_is_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.inV = 225.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_output_voltage_is_threshold_without_input(void) {
    UpsStatusSample s = sample("OL");
    s.hasOutV = true; s.outV = 230.0f;
    UpsStatusLine l = afterFirstLine(s);
    s.outV = 234.0f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
    s.outV = 235.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_output_voltage_change_with_input_is_not_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.outV = 210.0f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
}

void test_runtime_and_load_changes_are_not_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.runtime = 600.0f;
    s.load = 75.0f;
    TEST_ASSERT_FALSE(l.due(s, 1000));
}

void test_field_appearing_is_due(void) {
    UpsStatusSample s = sample("OL");
    s.hasCharge = true; s.charge = 100.0f;
    UpsStatusLine l = afterFirstLine(s);
    s.hasRuntime = true; s.runtime = 2520.0f;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_field_disappearing_is_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    s.hasLoad = false;
    TEST_ASSERT_TRUE(l.due(s, 1000));
}

void test_reset_makes_next_sample_due(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l = afterFirstLine(s);
    TEST_ASSERT_FALSE(l.due(s, 1000));
    l.reset();
    TEST_ASSERT_TRUE(l.due(s, 2000));
}

void test_reminder_across_millis_wrap(void) {
    UpsStatusSample s = stable();
    UpsStatusLine l;
    l.written(s, 0xFFFFF000UL);
    TEST_ASSERT_FALSE(l.due(s, 0x00010000UL));
    TEST_ASSERT_TRUE(l.due(s, 0xFFFFF000UL + 15 * MIN));
}

void test_format_full_line(void) {
    UpsStatusSample s = stable();
    s.inV = 230.6f;
    s.outV = 230.4f;
    char line[160];
    size_t n = UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[UPS] OL CHRG | charge 100% | runtime 42 min | load 18% | in 231 V | out 230 V", line);
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
}

void test_format_only_served_fields(void) {
    UpsStatusSample s = sample("OB DISCHRG");
    s.hasCharge = true; s.charge = 87.0f;
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] OB DISCHRG | charge 87%", line);
    TEST_ASSERT_NULL(strstr(line, "--"));
}

void test_format_input_without_output(void) {
    UpsStatusSample s = sample("OL");
    s.hasInV = true; s.inV = 229.4f;
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] OL | in 229 V", line);
}

void test_format_empty_status(void) {
    UpsStatusSample s = sample("");
    s.hasCharge = true; s.charge = 87.0f;
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] charge 87%", line);
}

void test_format_nothing_served(void) {
    UpsStatusSample s = sample("");
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS]", line);
    TEST_ASSERT_NULL(strstr(line, "--"));
}

void test_format_rounds_runtime_to_minutes(void) {
    UpsStatusSample s = sample("OL");
    s.hasRuntime = true; s.runtime = 89.0f;
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[UPS] OL | runtime 1 min", line);
}

void test_format_truncates_short_buffer(void) {
    UpsStatusSample s = stable();
    char line[16];
    memset(line, 'x', sizeof(line));
    size_t n = UpsStatusLine::format(s, line, sizeof(line));
    TEST_ASSERT_TRUE(n < sizeof(line));
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
    TEST_ASSERT_EQUAL_STRING_LEN("[UPS] OL CHRG", line, 13);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_first_sample_is_due);
    RUN_TEST(test_unchanged_for_15_minutes_writes_one_line);
    RUN_TEST(test_reminder_after_15_minutes);
    RUN_TEST(test_status_change_is_due);
    RUN_TEST(test_charge_down_one_point_is_due);
    RUN_TEST(test_charge_up_one_point_is_due);
    RUN_TEST(test_charge_change_under_one_point_is_not_due);
    RUN_TEST(test_charge_drift_compares_with_last_written_line);
    RUN_TEST(test_input_voltage_plus_4_is_not_due);
    RUN_TEST(test_input_voltage_plus_5_is_due);
    RUN_TEST(test_input_voltage_minus_5_is_due);
    RUN_TEST(test_output_voltage_is_threshold_without_input);
    RUN_TEST(test_output_voltage_change_with_input_is_not_due);
    RUN_TEST(test_runtime_and_load_changes_are_not_due);
    RUN_TEST(test_field_appearing_is_due);
    RUN_TEST(test_field_disappearing_is_due);
    RUN_TEST(test_reset_makes_next_sample_due);
    RUN_TEST(test_reminder_across_millis_wrap);
    RUN_TEST(test_format_full_line);
    RUN_TEST(test_format_only_served_fields);
    RUN_TEST(test_format_input_without_output);
    RUN_TEST(test_format_empty_status);
    RUN_TEST(test_format_nothing_served);
    RUN_TEST(test_format_rounds_runtime_to_minutes);
    RUN_TEST(test_format_truncates_short_buffer);
    return UNITY_END();
}
