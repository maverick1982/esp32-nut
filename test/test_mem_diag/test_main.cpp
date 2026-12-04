#include <unity.h>
#include <string.h>
#include "core/alloc_fail_record.h"

// US-156: record of the failed heap allocations, kept across a software restart, and the
// limit of one "Allocation failed" line every 60 s

// The canary after the record catches a write past the task name
struct Guarded {
    AllocFailRecord rec;
    uint32_t canary;
};

static Guarded g;
static AllocFailRecord prev;

void setUp(void) {
    memset(&g, 0x5A, sizeof(g)); // RTC memory is not cleared
    g.canary = 0xDEADBEEFu;
    memset(&prev, 0x5A, sizeof(prev));
    bool has_prev = true;
    alloc_fail_boot(&g.rec, false, &prev, &has_prev);
}
void tearDown(void) {}

// --- alloc_fail_note ---

void test_note_counts_and_keeps_the_last(void) {
    TEST_ASSERT_EQUAL_UINT32(0, g.rec.count);
    alloc_fail_note(&g.rec, 4096, 0x1800, "ups_poll", 12);
    TEST_ASSERT_EQUAL_UINT32(1, g.rec.count);
    alloc_fail_note(&g.rec, 8388608, 0x0804, "loopTask", 70);
    TEST_ASSERT_EQUAL_UINT32(2, g.rec.count);
    TEST_ASSERT_EQUAL_UINT32(8388608, g.rec.size);
    TEST_ASSERT_EQUAL_HEX32(0x0804, g.rec.caps);
    TEST_ASSERT_EQUAL_UINT32(70, g.rec.uptime_s);
    TEST_ASSERT_EQUAL_STRING("loopTask", g.rec.task);
}

void test_note_count_saturates(void) {
    g.rec.count = UINT32_MAX;
    alloc_fail_note(&g.rec, 1, 0, "t", 1);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, g.rec.count);
}

void test_note_long_task_name_is_cut(void) {
    alloc_fail_note(&g.rec, 1, 0, "a_task_name_much_longer_than_16", 1);
    TEST_ASSERT_EQUAL_STRING("a_task_name_muc", g.rec.task);
    TEST_ASSERT_EQUAL_UINT32(ALLOC_FAIL_TASK_LEN - 1, strlen(g.rec.task));
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEFu, g.canary);
}

void test_note_without_task_name(void) {
    alloc_fail_note(&g.rec, 1, 0, nullptr, 1);
    TEST_ASSERT_EQUAL_STRING("?", g.rec.task);
}

void test_note_null_record_is_ignored(void) {
    alloc_fail_note(nullptr, 1, 0, "t", 1);
}

// --- alloc_fail_boot ---

void test_boot_hands_over_the_previous_boot_after_a_software_restart(void) {
    alloc_fail_note(&g.rec, 100, 0x1800, "loopTask", 5);
    alloc_fail_note(&g.rec, 200, 0x1800, "loopTask", 6);
    alloc_fail_note(&g.rec, 300, 0x0804, "ups_poll", 7);
    bool has_prev = false;
    alloc_fail_boot(&g.rec, true, &prev, &has_prev);
    TEST_ASSERT_TRUE(has_prev);
    TEST_ASSERT_EQUAL_UINT32(3, prev.count);
    TEST_ASSERT_EQUAL_UINT32(300, prev.size);
    TEST_ASSERT_EQUAL_HEX32(0x0804, prev.caps);
    TEST_ASSERT_EQUAL_UINT32(7, prev.uptime_s);
    TEST_ASSERT_EQUAL_STRING("ups_poll", prev.task);
    // Armed again, empty
    TEST_ASSERT_EQUAL_HEX32(ALLOC_FAIL_MAGIC, g.rec.magic);
    TEST_ASSERT_EQUAL_UINT32(0, g.rec.count);
    TEST_ASSERT_EQUAL_STRING("", g.rec.task);
}

void test_boot_after_power_on_drops_the_record(void) {
    alloc_fail_note(&g.rec, 100, 0, "loopTask", 5);
    bool has_prev = true;
    alloc_fail_boot(&g.rec, false, &prev, &has_prev);
    TEST_ASSERT_FALSE(has_prev);
    TEST_ASSERT_EQUAL_HEX32(ALLOC_FAIL_MAGIC, g.rec.magic);
    TEST_ASSERT_EQUAL_UINT32(0, g.rec.count);
}

void test_boot_with_a_wrong_magic_drops_the_record(void) {
    alloc_fail_note(&g.rec, 100, 0, "loopTask", 5);
    g.rec.magic = 0x12345678u;
    bool has_prev = true;
    alloc_fail_boot(&g.rec, true, &prev, &has_prev);
    TEST_ASSERT_FALSE(has_prev);
    TEST_ASSERT_EQUAL_HEX32(ALLOC_FAIL_MAGIC, g.rec.magic);
}

void test_boot_without_failures_has_no_previous_boot(void) {
    bool has_prev = true;
    alloc_fail_boot(&g.rec, true, &prev, &has_prev);
    TEST_ASSERT_FALSE(has_prev);
}

void test_boot_with_rtc_garbage_keeps_the_copy_inside_the_buffers(void) {
    memset(&g.rec, 0xA5, sizeof(g.rec)); // task name not terminated
    g.rec.magic = ALLOC_FAIL_MAGIC;
    bool has_prev = false;
    alloc_fail_boot(&g.rec, true, &prev, &has_prev);
    TEST_ASSERT_TRUE(has_prev);
    TEST_ASSERT_EQUAL_UINT32(ALLOC_FAIL_TASK_LEN - 1, strlen(prev.task));
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEFu, g.canary);
}

// --- mem_warn_due ---

void test_limiter_first_failure_is_logged_at_once(void) {
    MemWarnLimiter l = {};
    uint32_t not_logged = 99;
    TEST_ASSERT_TRUE(mem_warn_due(&l, 1, 1000, &not_logged));
    TEST_ASSERT_EQUAL_UINT32(0, not_logged);
}

void test_limiter_holds_lines_for_60_s_and_counts_the_ones_not_written(void) {
    MemWarnLimiter l = {};
    uint32_t not_logged = 99;
    TEST_ASSERT_TRUE(mem_warn_due(&l, 1, 1000, &not_logged));
    TEST_ASSERT_FALSE(mem_warn_due(&l, 2, 11000, &not_logged));
    TEST_ASSERT_FALSE(mem_warn_due(&l, 2, 60999, &not_logged));
    TEST_ASSERT_TRUE(mem_warn_due(&l, 3, 61001, &not_logged));
    TEST_ASSERT_EQUAL_UINT32(1, not_logged); // the second one was not written
}

void test_limiter_writes_nothing_without_new_failures(void) {
    MemWarnLimiter l = {};
    uint32_t not_logged = 0;
    TEST_ASSERT_FALSE(mem_warn_due(&l, 0, 1000, &not_logged));
    TEST_ASSERT_TRUE(mem_warn_due(&l, 1, 1000, &not_logged));
    TEST_ASSERT_FALSE(mem_warn_due(&l, 1, 200000, &not_logged));
}

void test_limiter_survives_the_millis_wrap(void) {
    MemWarnLimiter l = {};
    uint32_t not_logged = 0;
    TEST_ASSERT_TRUE(mem_warn_due(&l, 1, 0xFFFFF000u, &not_logged));
    TEST_ASSERT_FALSE(mem_warn_due(&l, 2, 0x00001000u, &not_logged)); // 8 s later
    TEST_ASSERT_TRUE(mem_warn_due(&l, 2, 0x0000F000u, &not_logged));  // 65.5 s later
    TEST_ASSERT_EQUAL_UINT32(0, not_logged);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_note_counts_and_keeps_the_last);
    RUN_TEST(test_note_count_saturates);
    RUN_TEST(test_note_long_task_name_is_cut);
    RUN_TEST(test_note_without_task_name);
    RUN_TEST(test_note_null_record_is_ignored);
    RUN_TEST(test_boot_hands_over_the_previous_boot_after_a_software_restart);
    RUN_TEST(test_boot_after_power_on_drops_the_record);
    RUN_TEST(test_boot_with_a_wrong_magic_drops_the_record);
    RUN_TEST(test_boot_without_failures_has_no_previous_boot);
    RUN_TEST(test_boot_with_rtc_garbage_keeps_the_copy_inside_the_buffers);
    RUN_TEST(test_limiter_first_failure_is_logged_at_once);
    RUN_TEST(test_limiter_holds_lines_for_60_s_and_counts_the_ones_not_written);
    RUN_TEST(test_limiter_writes_nothing_without_new_failures);
    RUN_TEST(test_limiter_survives_the_millis_wrap);
    return UNITY_END();
}
