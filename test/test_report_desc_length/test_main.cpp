#include <unity.h>
#include "ReportDescLength.h"

// US-166 (issue #195): lengths of the report descriptor tried in order, as rdlens[] of
// nut_repo/drivers/libusb1.c since 09240dc. Method 1 is the HID descriptor read with
// GET_DESCRIPTOR (type 0x21), method 2 is wReportDescriptorLength of the configuration
// descriptor; -1 means failed or not read. For 3746:ffff the longer one goes first.

void setUp(void) {}
void tearDown(void) {}

static void assertAttempts(const ReportDescLength::Attempts& a, uint8_t count,
                           uint16_t first = 0, uint16_t second = 0) {
    TEST_ASSERT_EQUAL_UINT8(count, a.count);
    if (count > 0) TEST_ASSERT_EQUAL_UINT16(first, a.len[0]);
    if (count > 1) TEST_ASSERT_EQUAL_UINT16(second, a.len[1]);
}

void test_ecoflow_longer_hid_descriptor_first(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 600, 376), 2, 600, 376);
}

void test_ecoflow_longer_config_descriptor_first(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 376, 600), 2, 600, 376);
}

void test_ecoflow_equal_lengths_tried_once(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 376, 376), 1, 376);
}

void test_ecoflow_hid_descriptor_failed(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, -1, 376), 1, 376);
}

void test_ecoflow_config_descriptor_failed(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 600, -1), 1, 600);
}

void test_ecoflow_both_failed(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, -1, -1), 0);
}

void test_ecoflow_longer_over_limit_skipped(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 6145, 376), 1, 376);
}

void test_ecoflow_both_over_limit(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 7000, 6145), 0);
}

// US-172 (discussion #212): the limit is MAX_REPORT_SIZE (0x1800) of libusb1.c
void test_ecoflow_limit_itself_accepted(void) {
    TEST_ASSERT_EQUAL_UINT16(6144, ReportDescLength::MAX_LENGTH);
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 6144, 376), 2, 6144, 376);
}

// The Eaton 5PX declares 2580 bytes, over the earlier limit of 2048 (discussion #212)
void test_eaton_5px_length_accepted(void) {
    assertAttempts(ReportDescLength::order(0x0463, 0xFFFF, -1, 2580), 1, 2580);
}

void test_over_limit_skipped_for_other_devices(void) {
    assertAttempts(ReportDescLength::order(0x0463, 0xFFFF, -1, 6145), 0);
}

void test_zero_length_skipped(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0xFFFF, 0, 376), 1, 376);
}

void test_other_device_uses_config_descriptor_only(void) {
    assertAttempts(ReportDescLength::order(0x0463, 0xFFFF, -1, 1217), 1, 1217);
}

void test_other_ecoflow_pid_uses_config_descriptor_only(void) {
    assertAttempts(ReportDescLength::order(0x3746, 0x0001, -1, 376), 1, 376);
}

void test_default_order_config_descriptor_first(void) {
    // Default branch of libusb1.c: method 2 first, method 1 as the fallback
    assertAttempts(ReportDescLength::order(0x0463, 0xFFFF, 600, 376), 2, 376, 600);
}

void test_reads_hid_descriptor_only_for_3746_ffff(void) {
    TEST_ASSERT_TRUE(ReportDescLength::readsHidDescriptor(0x3746, 0xFFFF));
    TEST_ASSERT_FALSE(ReportDescLength::readsHidDescriptor(0x3746, 0x0001));
    TEST_ASSERT_FALSE(ReportDescLength::readsHidDescriptor(0x0463, 0xFFFF));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ecoflow_longer_hid_descriptor_first);
    RUN_TEST(test_ecoflow_longer_config_descriptor_first);
    RUN_TEST(test_ecoflow_equal_lengths_tried_once);
    RUN_TEST(test_ecoflow_hid_descriptor_failed);
    RUN_TEST(test_ecoflow_config_descriptor_failed);
    RUN_TEST(test_ecoflow_both_failed);
    RUN_TEST(test_ecoflow_longer_over_limit_skipped);
    RUN_TEST(test_ecoflow_both_over_limit);
    RUN_TEST(test_ecoflow_limit_itself_accepted);
    RUN_TEST(test_eaton_5px_length_accepted);
    RUN_TEST(test_over_limit_skipped_for_other_devices);
    RUN_TEST(test_zero_length_skipped);
    RUN_TEST(test_other_device_uses_config_descriptor_only);
    RUN_TEST(test_other_ecoflow_pid_uses_config_descriptor_only);
    RUN_TEST(test_default_order_config_descriptor_first);
    RUN_TEST(test_reads_hid_descriptor_only_for_3746_ffff);
    return UNITY_END();
}
