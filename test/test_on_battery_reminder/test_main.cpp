#include <unity.h>
#include "core/on_battery_reminder.h"

void setUp(void) {}
void tearDown(void) {}

void test_zero_interval_never_sends_reminders(void) {
    OnBatteryReminder reminder;
    TEST_ASSERT_FALSE(reminder.due(true, 0, 1000));
    TEST_ASSERT_FALSE(reminder.due(true, 0, 3600000));
}

void test_first_reminder_is_due_after_the_interval(void) {
    OnBatteryReminder reminder;
    TEST_ASSERT_FALSE(reminder.due(true, 15, 1000));
    TEST_ASSERT_FALSE(reminder.due(true, 15, 900999));
    TEST_ASSERT_TRUE(reminder.due(true, 15, 901000));
}

void test_due_stays_pending_until_notification_is_queued(void) {
    OnBatteryReminder reminder;
    TEST_ASSERT_FALSE(reminder.due(true, 1, 0));
    TEST_ASSERT_TRUE(reminder.due(true, 1, 60000));
    TEST_ASSERT_TRUE(reminder.due(true, 1, 61000));
    reminder.notified(61000);
    TEST_ASSERT_FALSE(reminder.due(true, 1, 120999));
    TEST_ASSERT_TRUE(reminder.due(true, 1, 121000));
}

void test_leaving_battery_resets_the_reminder_schedule(void) {
    OnBatteryReminder reminder;
    TEST_ASSERT_FALSE(reminder.due(true, 10, 0));
    TEST_ASSERT_FALSE(reminder.due(false, 10, 600000));
    TEST_ASSERT_FALSE(reminder.due(true, 10, 700000));
    TEST_ASSERT_TRUE(reminder.due(true, 10, 1300000));
}

void test_interval_survives_millis_wrap(void) {
    OnBatteryReminder reminder;
    const uint32_t start = UINT32_MAX - 30000;
    TEST_ASSERT_FALSE(reminder.due(true, 1, start));
    TEST_ASSERT_FALSE(reminder.due(true, 1, start + 30000));
    TEST_ASSERT_FALSE(reminder.due(true, 1, start + 59999));
    TEST_ASSERT_TRUE(reminder.due(true, 1, start + 60000));
}

void test_long_interval_accumulates_across_uint32_half_range(void) {
    OnBatteryReminder reminder;
    TEST_ASSERT_FALSE(reminder.due(true, 65535, 0));
    TEST_ASSERT_FALSE(reminder.due(true, 65535, 0x80000000UL));
    TEST_ASSERT_TRUE(reminder.due(true, 65535, 0xF0000000UL));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_zero_interval_never_sends_reminders);
    RUN_TEST(test_first_reminder_is_due_after_the_interval);
    RUN_TEST(test_due_stays_pending_until_notification_is_queued);
    RUN_TEST(test_leaving_battery_resets_the_reminder_schedule);
    RUN_TEST(test_interval_survives_millis_wrap);
    RUN_TEST(test_long_interval_accumulates_across_uint32_half_range);
    return UNITY_END();
}
