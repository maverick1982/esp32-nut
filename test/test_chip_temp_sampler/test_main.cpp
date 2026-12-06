#include <unity.h>
#include <math.h>
#include "core/chip_temp_sampler.h"

// PR #177: the chip temperature is read every 30 s from loop(); the web server only reads
// the last value. A failed read is logged once, and so is the recovery.

static const uint32_t T = ChipTempSampler::INTERVAL_MS;

void setUp(void) {}
void tearDown(void) {}

void test_first_sample_is_due_at_once(void) {
    ChipTempSampler s;
    TEST_ASSERT_TRUE(s.due(0));
    TEST_ASSERT_TRUE(s.due(12345));
    TEST_ASSERT_FALSE(s.reading().valid);
}

void test_next_sample_after_the_interval(void) {
    ChipTempSampler s;
    s.record(1000, true, 31.0f);
    TEST_ASSERT_FALSE(s.due(1000));
    TEST_ASSERT_FALSE(s.due(1000 + T - 1));
    TEST_ASSERT_TRUE(s.due(1000 + T));
}

void test_interval_across_millis_wraparound(void) {
    ChipTempSampler s;
    s.record(0xFFFFFF00u, true, 31.0f);
    TEST_ASSERT_FALSE(s.due(0x00000010u));
    TEST_ASSERT_TRUE(s.due(0xFFFFFF00u + T));
}

void test_valid_read_is_kept(void) {
    ChipTempSampler s;
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::NONE, s.record(0, true, 30.8f));
    TEST_ASSERT_TRUE(s.reading().valid);
    TEST_ASSERT_EQUAL_FLOAT(30.8f, s.reading().celsius);
}

void test_failed_read_clears_the_value(void) {
    ChipTempSampler s;
    s.record(0, true, 30.8f);
    s.record(T, false, 0.0f);
    TEST_ASSERT_FALSE(s.reading().valid);
}

void test_failed_read_waits_for_the_interval(void) {
    ChipTempSampler s;
    s.record(0, false, 0.0f);
    TEST_ASSERT_FALSE(s.due(T - 1));
    TEST_ASSERT_TRUE(s.due(T));
}

void test_not_finite_value_is_a_failed_read(void) {
    ChipTempSampler s;
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::FAILED, s.record(0, true, NAN));
    TEST_ASSERT_FALSE(s.reading().valid);
}

// The driver switches to a higher range by itself and fails only outside -40..125 °C:
// a hot chip is the reading that matters most
void test_value_above_the_starting_range_is_kept(void) {
    ChipTempSampler s;
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::NONE, s.record(0, true, 95.5f));
    TEST_ASSERT_TRUE(s.reading().valid);
    TEST_ASSERT_EQUAL_FLOAT(95.5f, s.reading().celsius);
}

void test_failure_and_recovery_reported_once(void) {
    ChipTempSampler s;
    s.record(0, true, 30.0f);
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::FAILED, s.record(T, false, 0.0f));
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::NONE, s.record(2 * T, false, 0.0f));
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::RECOVERED, s.record(3 * T, true, 31.0f));
    TEST_ASSERT_EQUAL(ChipTempSampler::Event::NONE, s.record(4 * T, true, 31.5f));
    TEST_ASSERT_TRUE(s.reading().valid);
    TEST_ASSERT_EQUAL_FLOAT(31.5f, s.reading().celsius);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_first_sample_is_due_at_once);
    RUN_TEST(test_next_sample_after_the_interval);
    RUN_TEST(test_interval_across_millis_wraparound);
    RUN_TEST(test_valid_read_is_kept);
    RUN_TEST(test_failed_read_clears_the_value);
    RUN_TEST(test_failed_read_waits_for_the_interval);
    RUN_TEST(test_not_finite_value_is_a_failed_read);
    RUN_TEST(test_value_above_the_starting_range_is_kept);
    RUN_TEST(test_failure_and_recovery_reported_once);
    return UNITY_END();
}
