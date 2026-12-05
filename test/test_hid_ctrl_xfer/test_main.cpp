#include <unity.h>
#include "hid_ctrl_xfer.h"

// US-161 (issue #188): the data stage of a control IN request is rounded up to
// bMaxPacketSize0, as ESP-IDF does for its own requests, so a device that answers with
// more than wLength (within one packet) does not overrun the buffer the HCD programmed.
// OUT requests keep the exact length IDF requires.

void setUp(void) {}
void tearDown(void) {}

void test_in_size_rounds_up_to_mps8(void) {
    TEST_ASSERT_EQUAL_UINT32(16, hid_ctrl_xfer_size(true, 2, 8));
    TEST_ASSERT_EQUAL_UINT32(24, hid_ctrl_xfer_size(true, 9, 8));
}

void test_in_size_rounds_up_to_mps64(void) {
    TEST_ASSERT_EQUAL_UINT32(72, hid_ctrl_xfer_size(true, 2, 64));
    TEST_ASSERT_EQUAL_UINT32(264, hid_ctrl_xfer_size(true, 255, 64));
    TEST_ASSERT_EQUAL_UINT32(8 + 1280, hid_ctrl_xfer_size(true, 1217, 64));
}

void test_in_size_exact_multiples_unchanged(void) {
    TEST_ASSERT_EQUAL_UINT32(16, hid_ctrl_xfer_size(true, 8, 8));
    TEST_ASSERT_EQUAL_UINT32(72, hid_ctrl_xfer_size(true, 64, 64));
    TEST_ASSERT_EQUAL_UINT32(264, hid_ctrl_xfer_size(true, 256, 64));
}

void test_in_size_without_data_stage(void) {
    TEST_ASSERT_EQUAL_UINT32(8, hid_ctrl_xfer_size(true, 0, 8));
    TEST_ASSERT_EQUAL_UINT32(8, hid_ctrl_xfer_size(true, 0, 64));
}

void test_out_size_is_exact(void) {
    TEST_ASSERT_EQUAL_UINT32(10, hid_ctrl_xfer_size(false, 2, 64));
    TEST_ASSERT_EQUAL_UINT32(8, hid_ctrl_xfer_size(false, 0, 8));
    TEST_ASSERT_EQUAL_UINT32(263, hid_ctrl_xfer_size(false, 255, 8));
}

// bMaxPacketSize0 not read: exact length, the behaviour before US-161
void test_unknown_mps_keeps_exact_length(void) {
    TEST_ASSERT_EQUAL_UINT32(10, hid_ctrl_xfer_size(true, 2, 0));
}

void test_payload_exact_response(void) {
    TEST_ASSERT_EQUAL_UINT32(2, hid_ctrl_in_payload_len(10, 2));
}

void test_payload_short_response(void) {
    TEST_ASSERT_EQUAL_UINT32(1, hid_ctrl_in_payload_len(9, 2));
}

// APC padding, Liebert report 30: the caller never gets more than wLength bytes
void test_payload_longer_response_truncated(void) {
    TEST_ASSERT_EQUAL_UINT32(2, hid_ctrl_in_payload_len(16, 2));
}

void test_payload_without_data(void) {
    TEST_ASSERT_EQUAL_UINT32(0, hid_ctrl_in_payload_len(8, 2));
    TEST_ASSERT_EQUAL_UINT32(0, hid_ctrl_in_payload_len(5, 2));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_in_size_rounds_up_to_mps8);
    RUN_TEST(test_in_size_rounds_up_to_mps64);
    RUN_TEST(test_in_size_exact_multiples_unchanged);
    RUN_TEST(test_in_size_without_data_stage);
    RUN_TEST(test_out_size_is_exact);
    RUN_TEST(test_unknown_mps_keeps_exact_length);
    RUN_TEST(test_payload_exact_response);
    RUN_TEST(test_payload_short_response);
    RUN_TEST(test_payload_longer_response_truncated);
    RUN_TEST(test_payload_without_data);
    return UNITY_END();
}
