#include <unity.h>
#include <string.h>
#include "core/task_stacks.h"

// US-152: watched tasks picked out of the FreeRTOS snapshot, and the [DIAG] log line

static TaskStackReading out[TASK_STACKS_COUNT];

void setUp(void) {
    memset(out, 0x5A, sizeof(out));
}
void tearDown(void) {}

static const TaskStackSample ALL[] = {
    {"IDLE0", 900, false},
    {"usb_host_events", 2500, false},
    {"loopTask", 9876, false},
    {"tiT", 1800, false},
    {"ups_poll", 2100, false},
    {"ipc0", 600, false},
    {"log_out", 1500, false},
    {"USB HID Host", 5200, false},
    {"mqtt_task", 3100, false},
};

void test_all_watched_tasks_in_spec_order(void) {
    TEST_ASSERT_EQUAL_UINT32(6, task_stacks_select(ALL, sizeof(ALL) / sizeof(ALL[0]), out));
    const char* names[] = {"loopTask", "ups_poll", "USB HID Host", "usb_host_events", "log_out", "mqtt_task"};
    const uint32_t free_bytes[] = {9876, 2100, 5200, 2500, 1500, 3100};
    for (size_t i = 0; i < TASK_STACKS_COUNT; i++) {
        TEST_ASSERT_EQUAL_STRING(names[i], out[i].name);
        TEST_ASSERT_TRUE(out[i].present);
        TEST_ASSERT_EQUAL_UINT32(free_bytes[i], out[i].free_bytes);
    }
}

void test_missing_tasks_are_absent(void) {
    const TaskStackSample snap[] = {
        {"loopTask", 9000, false},
        {"ups_poll", 2000, false},
        {"USB HID Host", 5000, false},
        {"usb_host_events", 2400, false},
    };
    TEST_ASSERT_EQUAL_UINT32(4, task_stacks_select(snap, 4, out));
    TEST_ASSERT_EQUAL_STRING("log_out", out[4].name);
    TEST_ASSERT_FALSE(out[4].present);
    TEST_ASSERT_EQUAL_UINT32(0, out[4].free_bytes);
    // No MQTT use on: no MQTT task (US-168)
    TEST_ASSERT_EQUAL_STRING("mqtt_task", out[5].name);
    TEST_ASSERT_FALSE(out[5].present);
}

void test_deleted_task_is_absent(void) {
    const TaskStackSample snap[] = {
        {"loopTask", 9000, false},
        {"log_out", 1500, true},
    };
    TEST_ASSERT_EQUAL_UINT32(1, task_stacks_select(snap, 2, out));
    TEST_ASSERT_FALSE(out[4].present);
}

void test_similar_names_are_not_taken(void) {
    const TaskStackSample snap[] = {
        {"loopTask2", 1, false},
        {"ups_pol", 2, false},
        {"usb host events", 3, false},
        {"USB HID", 4, false},
        {nullptr, 5, false},
    };
    TEST_ASSERT_EQUAL_UINT32(0, task_stacks_select(snap, 5, out));
    for (size_t i = 0; i < TASK_STACKS_COUNT; i++) TEST_ASSERT_FALSE(out[i].present);
}

void test_empty_snapshot_still_names_the_tasks(void) {
    TEST_ASSERT_EQUAL_UINT32(0, task_stacks_select(nullptr, 0, out));
    for (size_t i = 0; i < TASK_STACKS_COUNT; i++) {
        TEST_ASSERT_EQUAL_STRING(TASK_STACKS_WATCHED[i], out[i].name);
        TEST_ASSERT_FALSE(out[i].present);
    }
}

void test_format_all_present(void) {
    task_stacks_select(ALL, sizeof(ALL) / sizeof(ALL[0]), out);
    char buf[160];
    size_t n = task_stacks_format(out, TASK_STACKS_COUNT, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("loopTask 9876, ups_poll 2100, USB HID Host 5200, usb_host_events 2500, "
                             "log_out 1500, mqtt_task 3100", buf);
    TEST_ASSERT_EQUAL_UINT32(strlen(buf), n);
}

void test_format_skips_absent_tasks(void) {
    const TaskStackSample snap[] = {
        {"ups_poll", 2000, false},
        {"log_out", 1500, false},
    };
    task_stacks_select(snap, 2, out);
    char buf[64];
    task_stacks_format(out, TASK_STACKS_COUNT, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("ups_poll 2000, log_out 1500", buf);
}

void test_format_small_buffer_is_cut_without_overflow(void) {
    task_stacks_select(ALL, sizeof(ALL) / sizeof(ALL[0]), out);
    struct {
        char buf[16];
        uint8_t canary[16];
    } guarded;
    memset(&guarded, 0xA5, sizeof(guarded));
    size_t n = task_stacks_format(out, TASK_STACKS_COUNT, guarded.buf, sizeof(guarded.buf));
    TEST_ASSERT_EQUAL_CHAR('\0', guarded.buf[sizeof(guarded.buf) - 1]);
    TEST_ASSERT_EQUAL_UINT32(sizeof(guarded.buf) - 1, n);
    TEST_ASSERT_EQUAL_UINT32(strlen(guarded.buf), n);
    TEST_ASSERT_EQUAL_STRING_LEN("loopTask 9876, ", guarded.buf, 15);
    for (size_t i = 0; i < sizeof(guarded.canary); i++) TEST_ASSERT_EQUAL_HEX8(0xA5, guarded.canary[i]);
}

void test_format_without_present_tasks_says_none(void) {
    task_stacks_select(nullptr, 0, out);
    char buf[32];
    TEST_ASSERT_EQUAL_UINT32(4, task_stacks_format(out, TASK_STACKS_COUNT, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("none", buf);
}

void test_format_zero_length_buffer_writes_nothing(void) {
    char buf[1] = {'x'};
    TEST_ASSERT_EQUAL_UINT32(0, task_stacks_format(out, TASK_STACKS_COUNT, buf, 0));
    TEST_ASSERT_EQUAL_CHAR('x', buf[0]);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_all_watched_tasks_in_spec_order);
    RUN_TEST(test_missing_tasks_are_absent);
    RUN_TEST(test_deleted_task_is_absent);
    RUN_TEST(test_similar_names_are_not_taken);
    RUN_TEST(test_empty_snapshot_still_names_the_tasks);
    RUN_TEST(test_format_all_present);
    RUN_TEST(test_format_skips_absent_tasks);
    RUN_TEST(test_format_small_buffer_is_cut_without_overflow);
    RUN_TEST(test_format_without_present_tasks_says_none);
    RUN_TEST(test_format_zero_length_buffer_writes_nothing);
    return UNITY_END();
}
