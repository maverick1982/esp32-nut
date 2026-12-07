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
    return UNITY_END();
}
