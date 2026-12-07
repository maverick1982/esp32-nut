#include <unity.h>
#include <string.h>
#include "UsbTrafficSummary.h"

// The [USB] traffic summary line: text unchanged (review S1, US-119, US-122, US-136, US-157)

void setUp(void) {}
void tearDown(void) {}

static UsbTrafficCounts base() {
    UsbTrafficCounts c;
    c.get_ok = 206;
    return c;
}

void test_format_base_line(void) {
    char line[224];
    size_t n = UsbTrafficSummary::format(base(), 60, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[USB] Last 60 s: 0 INPUT reports (0 packets), 206 GET_REPORT ok, 0 failed", line);
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
}

void test_format_input_reports(void) {
    UsbTrafficCounts c = base();
    c.input = 1040;
    c.in_packets = 1100;
    c.get_failed = 2;
    char line[224];
    UsbTrafficSummary::format(c, 61, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("[USB] Last 61 s: 1040 INPUT reports (1100 packets), 206 GET_REPORT ok, 2 failed", line);
}

void test_format_export_empty_answers(void) {
    UsbTrafficCounts c = base();
    c.diag_empty = 7;
    char line[224];
    UsbTrafficSummary::format(c, 60, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[USB] Last 60 s: 0 INPUT reports (0 packets), 206 GET_REPORT ok, 0 failed, 7 empty (export read)", line);
}

void test_format_port_cycles(void) {
    UsbTrafficCounts c = base();
    c.port_cycles = 1;
    char line[224];
    UsbTrafficSummary::format(c, 60, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[USB] Last 60 s: 0 INPUT reports (0 packets), 206 GET_REPORT ok, 0 failed, 1 USB port power cycles", line);
}

void test_format_ep0_cancels(void) {
    UsbTrafficCounts c = base();
    c.ep0_cancels = 3;
    char line[224];
    UsbTrafficSummary::format(c, 60, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[USB] Last 60 s: 0 INPUT reports (0 packets), 206 GET_REPORT ok, 0 failed, 3 EP0 cancels", line);
}

void test_format_qx_transfers(void) {
    UsbTrafficCounts c;
    c.qx_ok = 30;
    c.qx_failed = 1;
    char line[224];
    UsbTrafficSummary::format(c, 60, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[USB] Last 60 s: 0 INPUT reports (0 packets), 0 GET_REPORT ok, 0 failed, 30 Q* transfers ok, 1 failed", line);
}

void test_format_all_suffixes(void) {
    UsbTrafficCounts c = base();
    c.get_failed = 4;
    c.diag_empty = 7;
    c.port_cycles = 1;
    c.ep0_cancels = 3;
    c.qx_ok = 30;
    c.qx_failed = 1;
    char line[224];
    UsbTrafficSummary::format(c, 3600, line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING(
        "[USB] Last 3600 s: 0 INPUT reports (0 packets), 206 GET_REPORT ok, 4 failed, 7 empty (export read), "
        "1 USB port power cycles, 3 EP0 cancels, 30 Q* transfers ok, 1 failed", line);
}

void test_any_traffic(void) {
    UsbTrafficCounts c;
    TEST_ASSERT_FALSE(c.any());
    c.diag_empty = 1;
    TEST_ASSERT_TRUE(c.any());
}

void test_format_truncates_short_buffer(void) {
    char line[16];
    memset(line, 'x', sizeof(line));
    size_t n = UsbTrafficSummary::format(base(), 60, line, sizeof(line));
    TEST_ASSERT_TRUE(n < sizeof(line));
    TEST_ASSERT_EQUAL_UINT32(strlen(line), n);
    TEST_ASSERT_EQUAL_STRING_LEN("[USB] Last 60 s", line, 15);
}

// US-165: the line at the end of the first minute, of every minute with an error, otherwise
// the counters add up and the line comes once an hour

static const uint32_t MIN = 60UL * 1000UL;
static const uint32_t HOUR = 60UL * MIN;

static UsbTrafficCounts quietMinute() {
    UsbTrafficCounts c;
    c.get_ok = 214;
    return c;
}

// First line at the end of the first minute after the boot (time 0)
static UsbTrafficSummary afterFirstLine() {
    UsbTrafficSummary s;
    TEST_ASSERT_TRUE(s.endMinute(quietMinute(), MIN));
    s.written(MIN);
    return s;
}

void test_first_minute_with_traffic_is_due(void) {
    UsbTrafficSummary s;
    TEST_ASSERT_TRUE(s.endMinute(quietMinute(), MIN));
    TEST_ASSERT_EQUAL_UINT32(60, s.seconds(MIN));
    TEST_ASSERT_EQUAL_UINT32(214, s.totals().get_ok);
}

void test_quiet_minutes_add_up_until_the_hour(void) {
    UsbTrafficSummary s = afterFirstLine();
    uint32_t t = MIN;
    for (int i = 1; i < 60; i++) {
        t += MIN;
        TEST_ASSERT_FALSE(s.endMinute(quietMinute(), t));
    }
    t += MIN;
    TEST_ASSERT_TRUE(s.endMinute(quietMinute(), t));
    TEST_ASSERT_EQUAL_UINT32(3600, s.seconds(t));
    TEST_ASSERT_EQUAL_UINT32(60 * 214, s.totals().get_ok);
}

void test_written_clears_the_totals(void) {
    UsbTrafficSummary s = afterFirstLine();
    TEST_ASSERT_EQUAL_UINT32(0, s.totals().get_ok);
    TEST_ASSERT_FALSE(s.endMinute(quietMinute(), 2 * MIN));
    TEST_ASSERT_EQUAL_UINT32(214, s.totals().get_ok);
}

void test_failed_get_report_is_due_with_counters_since_last_line(void) {
    UsbTrafficSummary s = afterFirstLine();
    TEST_ASSERT_FALSE(s.endMinute(quietMinute(), 2 * MIN));
    TEST_ASSERT_FALSE(s.endMinute(quietMinute(), 3 * MIN));
    UsbTrafficCounts bad = quietMinute();
    bad.get_failed = 1;
    TEST_ASSERT_TRUE(s.endMinute(bad, 4 * MIN));
    TEST_ASSERT_EQUAL_UINT32(180, s.seconds(4 * MIN));
    TEST_ASSERT_EQUAL_UINT32(3 * 214, s.totals().get_ok);
    TEST_ASSERT_EQUAL_UINT32(1, s.totals().get_failed);
}

void test_each_error_kind_is_due(void) {
    for (int kind = 0; kind < 4; kind++) {
        UsbTrafficSummary s = afterFirstLine();
        UsbTrafficCounts c = quietMinute();
        if (kind == 0) c.qx_failed = 1;
        if (kind == 1) c.port_cycles = 1;
        if (kind == 2) c.ep0_cancels = 1;
        if (kind == 3) c.get_failed = 2;
        TEST_ASSERT_TRUE(s.endMinute(c, 2 * MIN));
    }
}

void test_export_empty_answers_are_not_errors(void) {
    UsbTrafficSummary s = afterFirstLine();
    UsbTrafficCounts c = quietMinute();
    c.diag_empty = 12;
    TEST_ASSERT_FALSE(s.endMinute(c, 2 * MIN));
    TEST_ASSERT_EQUAL_UINT32(12, s.totals().diag_empty);
}

void test_minute_without_traffic_writes_nothing_and_restarts(void) {
    UsbTrafficSummary s = afterFirstLine();
    UsbTrafficCounts none;
    TEST_ASSERT_FALSE(s.endMinute(none, HOUR + MIN));
    TEST_ASSERT_EQUAL_UINT32(0, s.seconds(HOUR + MIN));
    TEST_ASSERT_FALSE(s.endMinute(quietMinute(), HOUR + 2 * MIN));
    TEST_ASSERT_EQUAL_UINT32(60, s.seconds(HOUR + 2 * MIN));
}

void test_first_line_waits_for_traffic(void) {
    UsbTrafficSummary s;
    UsbTrafficCounts none;
    TEST_ASSERT_FALSE(s.endMinute(none, MIN));
    TEST_ASSERT_TRUE(s.endMinute(quietMinute(), 2 * MIN));
    TEST_ASSERT_EQUAL_UINT32(60, s.seconds(2 * MIN));
}

void test_hour_across_millis_wrap(void) {
    UsbTrafficSummary s;
    s.endMinute(quietMinute(), 0xFFFFF000UL);
    s.written(0xFFFFF000UL);
    TEST_ASSERT_FALSE(s.endMinute(quietMinute(), 0x00010000UL));
    TEST_ASSERT_TRUE(s.endMinute(quietMinute(), 0xFFFFF000UL + HOUR));
    TEST_ASSERT_EQUAL_UINT32(3600, s.seconds(0xFFFFF000UL + HOUR));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_format_base_line);
    RUN_TEST(test_format_input_reports);
    RUN_TEST(test_format_export_empty_answers);
    RUN_TEST(test_format_port_cycles);
    RUN_TEST(test_format_ep0_cancels);
    RUN_TEST(test_format_qx_transfers);
    RUN_TEST(test_format_all_suffixes);
    RUN_TEST(test_any_traffic);
    RUN_TEST(test_format_truncates_short_buffer);
    RUN_TEST(test_first_minute_with_traffic_is_due);
    RUN_TEST(test_quiet_minutes_add_up_until_the_hour);
    RUN_TEST(test_written_clears_the_totals);
    RUN_TEST(test_failed_get_report_is_due_with_counters_since_last_line);
    RUN_TEST(test_each_error_kind_is_due);
    RUN_TEST(test_export_empty_answers_are_not_errors);
    RUN_TEST(test_minute_without_traffic_writes_nothing_and_restarts);
    RUN_TEST(test_first_line_waits_for_traffic);
    RUN_TEST(test_hour_across_millis_wrap);
    return UNITY_END();
}
