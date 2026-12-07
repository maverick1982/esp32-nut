#include <unity.h>
#include "core/diag_log_policy.h"

// US-165: the [DIAG] Stack free and [DIAG] Heap lines only on a new minimum, plus a
// reminder every hour; the snapshot failure at most once an hour

void setUp(void) {}
void tearDown(void) {}

static const uint32_t MIN = 60UL * 1000UL;
static const uint32_t HOUR = 60UL * MIN;

// loopTask, ups_poll, USB HID Host, usb_host_events present; log_out absent
static void readings(TaskStackReading r[TASK_STACKS_COUNT]) {
    static const uint32_t free_bytes[TASK_STACKS_COUNT] = {9224, 4452, 6764, 3060, 0};
    for (size_t i = 0; i < TASK_STACKS_COUNT; i++) {
        r[i].name = TASK_STACKS_WATCHED[i];
        r[i].present = i < 4;
        r[i].free_bytes = free_bytes[i];
    }
}

static StackLogPolicy stackAfterFirstLine(const TaskStackReading r[TASK_STACKS_COUNT]) {
    StackLogPolicy p;
    TEST_ASSERT_TRUE(p.due(r, 0));
    p.written(r, 0);
    return p;
}

void test_stack_first_check_is_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p;
    TEST_ASSERT_TRUE(p.due(r, 60000));
}

void test_stack_unchanged_for_an_hour_writes_one_line(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    for (uint32_t t = MIN; t < HOUR; t += MIN) {
        TEST_ASSERT_FALSE(p.due(r, t));
    }
    TEST_ASSERT_FALSE(p.due(r, HOUR - 1));
    TEST_ASSERT_TRUE(p.due(r, HOUR));
}

void test_stack_drop_of_255_is_not_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    r[0].free_bytes -= 255;
    TEST_ASSERT_FALSE(p.due(r, MIN));
}

void test_stack_drop_of_256_is_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    r[1].free_bytes -= 256;
    TEST_ASSERT_TRUE(p.due(r, MIN));
}

void test_stack_growth_is_not_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    r[2].free_bytes += 1000;
    TEST_ASSERT_FALSE(p.due(r, MIN));
}

void test_stack_task_appearing_is_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    r[4].present = true;  // log_out: syslog turned on
    r[4].free_bytes = 2748;
    TEST_ASSERT_TRUE(p.due(r, MIN));
}

void test_stack_task_disappearing_is_due(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    r[4].present = true;
    r[4].free_bytes = 2748;
    StackLogPolicy p = stackAfterFirstLine(r);
    r[4].present = false;  // log_out: syslog turned off
    r[4].free_bytes = 0;
    TEST_ASSERT_TRUE(p.due(r, MIN));
}

void test_stack_drops_compare_with_last_written_line(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p = stackAfterFirstLine(r);
    r[0].free_bytes -= 200;
    TEST_ASSERT_FALSE(p.due(r, MIN));
    r[0].free_bytes -= 200;
    TEST_ASSERT_TRUE(p.due(r, 2 * MIN));
    p.written(r, 2 * MIN);
    TEST_ASSERT_FALSE(p.due(r, 3 * MIN));
}

void test_stack_reminder_across_millis_wrap(void) {
    TaskStackReading r[TASK_STACKS_COUNT];
    readings(r);
    StackLogPolicy p;
    p.written(r, 0xFFFFF000UL);
    TEST_ASSERT_FALSE(p.due(r, 0x00010000UL));
    TEST_ASSERT_TRUE(p.due(r, 0xFFFFF000UL + HOUR));
}

void test_heap_first_check_is_due(void) {
    HeapLogPolicy p;
    TEST_ASSERT_TRUE(p.due(121548, 60000));
}

void test_heap_drop_of_4095_is_not_due(void) {
    HeapLogPolicy p;
    p.written(121548, 0);
    TEST_ASSERT_FALSE(p.due(121548 - 4095, MIN));
}

void test_heap_drop_of_4096_is_due(void) {
    HeapLogPolicy p;
    p.written(121548, 0);
    TEST_ASSERT_TRUE(p.due(121548 - 4096, MIN));
}

void test_heap_drops_compare_with_last_written_line(void) {
    HeapLogPolicy p;
    p.written(121548, 0);
    TEST_ASSERT_FALSE(p.due(121548 - 3000, MIN));
    TEST_ASSERT_TRUE(p.due(121548 - 6000, 2 * MIN));
    p.written(121548 - 6000, 2 * MIN);
    TEST_ASSERT_FALSE(p.due(121548 - 9000, 3 * MIN));
}

void test_heap_unchanged_for_an_hour_writes_one_line(void) {
    HeapLogPolicy p;
    p.written(121548, 0);
    TEST_ASSERT_FALSE(p.due(121548, HOUR - 1));
    TEST_ASSERT_TRUE(p.due(121548, HOUR));
}

void test_heap_reminder_across_millis_wrap(void) {
    HeapLogPolicy p;
    p.written(121548, 0xFFFFF000UL);
    TEST_ASSERT_FALSE(p.due(121548, 0x00010000UL));
    TEST_ASSERT_TRUE(p.due(121548, 0xFFFFF000UL + HOUR));
}

void test_throttle_first_take_then_once_an_hour(void) {
    HourlyThrottle t;
    TEST_ASSERT_TRUE(t.take(60000));
    TEST_ASSERT_FALSE(t.take(60000 + MIN));
    TEST_ASSERT_FALSE(t.take(60000 + HOUR - 1));
    TEST_ASSERT_TRUE(t.take(60000 + HOUR));
    TEST_ASSERT_FALSE(t.take(60000 + HOUR + MIN));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_stack_first_check_is_due);
    RUN_TEST(test_stack_unchanged_for_an_hour_writes_one_line);
    RUN_TEST(test_stack_drop_of_255_is_not_due);
    RUN_TEST(test_stack_drop_of_256_is_due);
    RUN_TEST(test_stack_growth_is_not_due);
    RUN_TEST(test_stack_task_appearing_is_due);
    RUN_TEST(test_stack_task_disappearing_is_due);
    RUN_TEST(test_stack_drops_compare_with_last_written_line);
    RUN_TEST(test_stack_reminder_across_millis_wrap);
    RUN_TEST(test_heap_first_check_is_due);
    RUN_TEST(test_heap_drop_of_4095_is_not_due);
    RUN_TEST(test_heap_drop_of_4096_is_due);
    RUN_TEST(test_heap_drops_compare_with_last_written_line);
    RUN_TEST(test_heap_unchanged_for_an_hour_writes_one_line);
    RUN_TEST(test_heap_reminder_across_millis_wrap);
    RUN_TEST(test_throttle_first_take_then_once_an_hour);
    return UNITY_END();
}
