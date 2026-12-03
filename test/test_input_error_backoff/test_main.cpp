#include <unity.h>
#include "InputErrorBackoff.h"

// Issue #36: the interface restarts after IN pipe errors are spaced out, and the board
// restart waits until the errors have gone on for a while

typedef InputErrorBackoff B;

void setUp(void) {}
void tearDown(void) {}

// Feeds one error and runs the restart as soon as it is due; returns the time of the restart
static uint32_t errorAndRecover(B& b, uint32_t now) {
    TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
    TEST_ASSERT_TRUE(b.pending());
    uint32_t at = now + b.delayMs();
    TEST_ASSERT_FALSE(b.due(at - 1));
    TEST_ASSERT_TRUE(b.due(at));
    b.onRecoveryStarted();
    TEST_ASSERT_FALSE(b.pending());
    return at;
}

void test_idle_by_default(void) {
    B b;
    TEST_ASSERT_FALSE(b.pending());
    TEST_ASSERT_FALSE(b.due(100000));
    TEST_ASSERT_EQUAL_UINT8(0, b.recoveries());
    TEST_ASSERT_EQUAL_UINT32(0, b.streakMs(5000));
}

void test_first_restart_waits_first_delay(void) {
    B b;
    TEST_ASSERT_TRUE(b.onError(1000) == B::Action::RECOVER);
    TEST_ASSERT_EQUAL_UINT32(B::FIRST_DELAY_MS, b.delayMs());
    TEST_ASSERT_FALSE(b.due(1000));
    TEST_ASSERT_FALSE(b.due(1000 + B::FIRST_DELAY_MS - 1));
    TEST_ASSERT_TRUE(b.due(1000 + B::FIRST_DELAY_MS));
    TEST_ASSERT_EQUAL_UINT8(1, b.recoveries());
}

void test_delay_doubles_up_to_max(void) {
    B b;
    uint32_t now = 1000;
    uint32_t expected = B::FIRST_DELAY_MS;
    for (int i = 0; i < 12; i++) {
        // Errors closer than ESCALATE_AFTER_MS in total: always RECOVER
        TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
        TEST_ASSERT_EQUAL_UINT32(expected, b.delayMs());
        b.onRecoveryStarted();
        now += 10;
        expected = (expected * 2 > B::MAX_DELAY_MS) ? B::MAX_DELAY_MS : expected * 2;
    }
    TEST_ASSERT_EQUAL_UINT32(B::MAX_DELAY_MS, b.delayMs());
}

// Errors 50 ms after every interface restart until onError() escalates; returns the action
static B::Action runUntilEscalation(B& b, uint32_t& now) {
    for (;;) {
        B::Action a = b.onError(now);
        if (a != B::Action::RECOVER) return a;
        now += b.delayMs();
        b.onRecoveryStarted();
        now += 50 + 80;
    }
}

// The trace of the Powercom (issue #36): a new error 50 ms after every restart. The old
// code restarted the board after 0.4 s; now the escalation waits ESCALATE_AFTER_MS, and the
// first one power-cycles the USB port (issue #163).
void test_continuous_errors_escalate_after_escalate_time(void) {
    B b;
    const uint32_t t0 = 25539219;
    uint32_t now = t0;
    int recoveries = 0;
    for (;;) {
        B::Action a = b.onError(now);
        if (a != B::Action::RECOVER) {
            TEST_ASSERT_TRUE(a == B::Action::CYCLE_PORT);
            break;
        }
        recoveries++;
        TEST_ASSERT_TRUE(now - t0 < B::ESCALATE_AFTER_MS);
        now += b.delayMs();
        b.onRecoveryStarted();
        now += 50 + 80; // pipe start, then the next error
    }
    TEST_ASSERT_TRUE(now - t0 >= B::ESCALATE_AFTER_MS);
    TEST_ASSERT_TRUE(now - t0 < B::ESCALATE_AFTER_MS + B::MAX_DELAY_MS + 200);
    TEST_ASSERT_TRUE(recoveries >= B::MIN_RECOVERIES);
    TEST_ASSERT_FALSE(b.pending());
}

// Issue #163: the IN pipe stuck again after the port cycle restarts the board
void test_second_escalation_within_gap_restarts(void) {
    B b;
    uint32_t now = 1000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::CYCLE_PORT);
    b.reset(); // the cycle disconnects the UPS, the new claim resets again
    now += 3000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::RESTART);
    TEST_ASSERT_FALSE(b.pending());
}

// A new streak PORT_CYCLE_GAP_MS after the last cycle gets a cycle again
void test_escalation_after_gap_cycles_again(void) {
    B b;
    uint32_t now = 1000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::CYCLE_PORT);
    const uint32_t cycled_at = now;
    b.reset();
    now = cycled_at + B::PORT_CYCLE_GAP_MS - B::ESCALATE_AFTER_MS - 5000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::RESTART);
    TEST_ASSERT_TRUE(now - cycled_at < B::PORT_CYCLE_GAP_MS);
    b.reset();
    now = cycled_at + B::PORT_CYCLE_GAP_MS;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::CYCLE_PORT);
}

void test_cycle_gap_across_millis_wrap(void) {
    B b;
    uint32_t now = 0xFFFFFFFFu - 2000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::CYCLE_PORT); // past the wrap
    b.reset();
    now += 1000;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::RESTART);
}

void test_restart_needs_min_recoveries(void) {
    B b;
    // Two errors far apart in time but closer than QUIET_RESET_MS
    TEST_ASSERT_TRUE(b.onError(1000) == B::Action::RECOVER);
    b.onRecoveryStarted();
    TEST_ASSERT_TRUE(b.onError(1000 + B::ESCALATE_AFTER_MS + 1) == B::Action::RECOVER);
    b.onRecoveryStarted();
    TEST_ASSERT_TRUE(b.onError(1000 + B::ESCALATE_AFTER_MS + 2) == B::Action::RECOVER);
    b.onRecoveryStarted();
    TEST_ASSERT_EQUAL_UINT8(B::MIN_RECOVERIES, b.recoveries());
    TEST_ASSERT_TRUE(b.onError(1000 + B::ESCALATE_AFTER_MS + 3) == B::Action::CYCLE_PORT);
}

void test_reset_ends_the_streak(void) {
    B b;
    uint32_t now = 1000;
    for (int i = 0; i < 5; i++) now = errorAndRecover(b, now) + 50;
    b.reset(); // INPUT report, claim or disconnection
    TEST_ASSERT_FALSE(b.pending());
    TEST_ASSERT_EQUAL_UINT8(0, b.recoveries());
    now += B::ESCALATE_AFTER_MS;
    TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
    TEST_ASSERT_EQUAL_UINT32(B::FIRST_DELAY_MS, b.delayMs());
    TEST_ASSERT_EQUAL_UINT8(1, b.recoveries());
}

void test_disconnection_while_pending_clears_it(void) {
    B b;
    TEST_ASSERT_TRUE(b.onError(1000) == B::Action::RECOVER);
    TEST_ASSERT_TRUE(b.pending());
    b.reset();
    TEST_ASSERT_FALSE(b.pending());
    TEST_ASSERT_FALSE(b.due(1000 + B::FIRST_DELAY_MS));
}

void test_input_ends_the_streak(void) {
    B b;
    uint32_t now = 1000;
    for (int i = 0; i < 4; i++) now = errorAndRecover(b, now) + 50;
    b.onInput();
    TEST_ASSERT_EQUAL_UINT8(0, b.recoveries());
    TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
    TEST_ASSERT_EQUAL_UINT32(B::FIRST_DELAY_MS, b.delayMs());
}

void test_input_queued_before_the_error_keeps_the_restart(void) {
    B b;
    TEST_ASSERT_TRUE(b.onError(1000) == B::Action::RECOVER);
    b.onInput(); // INPUT event dequeued after the error
    TEST_ASSERT_TRUE(b.pending());
    TEST_ASSERT_TRUE(b.due(1000 + B::FIRST_DELAY_MS));
    TEST_ASSERT_EQUAL_UINT8(1, b.recoveries());
}

void test_quiet_period_starts_a_new_streak(void) {
    B b;
    uint32_t now = 1000;
    for (int i = 0; i < 4; i++) now = errorAndRecover(b, now) + 50;
    // No error for QUIET_RESET_MS, and no INPUT report either (UPS without periodic INPUT)
    now += B::QUIET_RESET_MS;
    TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
    TEST_ASSERT_EQUAL_UINT32(B::FIRST_DELAY_MS, b.delayMs());
    TEST_ASSERT_EQUAL_UINT8(1, b.recoveries());
    TEST_ASSERT_EQUAL_UINT32(0, b.streakMs(now));
}

void test_sporadic_errors_never_restart(void) {
    B b;
    uint32_t now = 1000;
    for (int i = 0; i < 50; i++) {
        TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
        b.onRecoveryStarted();
        now += B::QUIET_RESET_MS + 1;
    }
}

void test_due_across_millis_wrap(void) {
    B b;
    const uint32_t t0 = 0xFFFFFFFFu - 50;
    TEST_ASSERT_TRUE(b.onError(t0) == B::Action::RECOVER);
    TEST_ASSERT_FALSE(b.due(t0 + B::FIRST_DELAY_MS - 1));
    TEST_ASSERT_TRUE(b.due(t0 + B::FIRST_DELAY_MS));
    b.onRecoveryStarted();
    TEST_ASSERT_EQUAL_UINT32(1000, b.streakMs(t0 + 1000));
}

// Issue #163, hotplug-v2 trace of the Vertiv: claim, first error 1-3 s later, then an error
// right after every interface restart. Returns the time from the first error to the escalation.
static uint32_t escalationAfterPlugIn(B& b, uint32_t claim_at, uint32_t first_error_after,
                                      B::Action expected) {
    b.onClaimed(claim_at);
    uint32_t now = claim_at + first_error_after;
    const uint32_t first_error = now;
    int recoveries = 0;
    for (;;) {
        B::Action a = b.onError(now);
        if (a != B::Action::RECOVER) {
            TEST_ASSERT_TRUE(a == expected);
            TEST_ASSERT_EQUAL_INT(B::MIN_RECOVERIES, recoveries);
            TEST_ASSERT_FALSE(b.pending());
            return now - first_error;
        }
        recoveries++;
        TEST_ASSERT_TRUE(b.earlyStreak());
        now += b.delayMs();
        b.onRecoveryStarted();
        now += 96; // the next error 96 ms after the restart, as in the syslog
    }
}

void test_plug_in_errors_cycle_after_min_recoveries(void) {
    B b;
    uint32_t ms = escalationAfterPlugIn(b, 1000, 3000, B::Action::CYCLE_PORT);
    // 100 + 200 + 400 ms of restarts: about 1 s instead of ESCALATE_AFTER_MS
    TEST_ASSERT_TRUE(ms < 1500);
    TEST_ASSERT_EQUAL_UINT32(3000, b.streakAfterClaimMs());
}

void test_streak_late_in_the_session_keeps_the_slow_path(void) {
    B b;
    b.onClaimed(1000);
    uint32_t now = 1000 + B::EARLY_STREAK_MS;
    const uint32_t t0 = now;
    TEST_ASSERT_TRUE(b.onError(now) == B::Action::RECOVER);
    TEST_ASSERT_FALSE(b.earlyStreak());
    b.onRecoveryStarted();
    now += 200;
    TEST_ASSERT_TRUE(runUntilEscalation(b, now) == B::Action::CYCLE_PORT);
    TEST_ASSERT_TRUE(now - t0 >= B::ESCALATE_AFTER_MS);
}

void test_streak_just_inside_the_early_window(void) {
    B b;
    b.onClaimed(1000);
    TEST_ASSERT_TRUE(b.onError(1000 + B::EARLY_STREAK_MS - 1) == B::Action::RECOVER);
    TEST_ASSERT_TRUE(b.earlyStreak());
}

// The cycle re-claims the UPS without forgetCycle() (its disconnection is ours): errors right
// after that claim mean the cycle did not help, and restart the board within about 1 s
void test_plug_in_errors_again_after_the_cycle_restart(void) {
    B b;
    uint32_t now = 1000;
    escalationAfterPlugIn(b, now, 3000, B::Action::CYCLE_PORT);
    now += 3000 + 1500 + 2100; // the UPS back after the cycle
    uint32_t ms = escalationAfterPlugIn(b, now, 1000, B::Action::RESTART);
    TEST_ASSERT_TRUE(ms < 1500);
}

// Replug 2 of the field test: the cable pulled 62 s after the cycle of replug 1. With
// forgetCycle() on that disconnection it gets its own cycle, not the board restart.
void test_replug_after_a_cycle_gets_its_own_cycle(void) {
    B b;
    uint32_t now = 1000;
    escalationAfterPlugIn(b, now, 3000, B::Action::CYCLE_PORT);
    b.reset();       // our cycle's disconnection: the cycle is not forgotten
    now += 6600;
    b.onClaimed(now);
    now += 62000;
    b.reset();       // the cable pulled
    b.forgetCycle();
    now += 12000;
    escalationAfterPlugIn(b, now, 2000, B::Action::CYCLE_PORT);
}

// The same replug without forgetCycle() restarts the board, as hotplug-v2 did
void test_replug_without_forget_restarts(void) {
    B b;
    uint32_t now = 1000;
    escalationAfterPlugIn(b, now, 3000, B::Action::CYCLE_PORT);
    now += 6600 + 62000 + 12000;
    escalationAfterPlugIn(b, now, 2000, B::Action::RESTART);
}

void test_on_claimed_ends_a_pending_streak(void) {
    B b;
    TEST_ASSERT_TRUE(b.onError(1000) == B::Action::RECOVER);
    TEST_ASSERT_TRUE(b.pending());
    b.onClaimed(1050);
    TEST_ASSERT_FALSE(b.pending());
    TEST_ASSERT_EQUAL_UINT8(0, b.recoveries());
    TEST_ASSERT_FALSE(b.earlyStreak());
    TEST_ASSERT_EQUAL_UINT32(0, b.streakAfterClaimMs());
}

void test_early_window_across_millis_wrap(void) {
    B b;
    uint32_t ms = escalationAfterPlugIn(b, 0xFFFFFFFFu - 1000, 2000, B::Action::CYCLE_PORT);
    TEST_ASSERT_TRUE(ms < 1500);
    TEST_ASSERT_EQUAL_UINT32(2000, b.streakAfterClaimMs());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_idle_by_default);
    RUN_TEST(test_first_restart_waits_first_delay);
    RUN_TEST(test_delay_doubles_up_to_max);
    RUN_TEST(test_continuous_errors_escalate_after_escalate_time);
    RUN_TEST(test_second_escalation_within_gap_restarts);
    RUN_TEST(test_escalation_after_gap_cycles_again);
    RUN_TEST(test_cycle_gap_across_millis_wrap);
    RUN_TEST(test_restart_needs_min_recoveries);
    RUN_TEST(test_reset_ends_the_streak);
    RUN_TEST(test_disconnection_while_pending_clears_it);
    RUN_TEST(test_input_ends_the_streak);
    RUN_TEST(test_input_queued_before_the_error_keeps_the_restart);
    RUN_TEST(test_quiet_period_starts_a_new_streak);
    RUN_TEST(test_sporadic_errors_never_restart);
    RUN_TEST(test_due_across_millis_wrap);
    RUN_TEST(test_plug_in_errors_cycle_after_min_recoveries);
    RUN_TEST(test_streak_late_in_the_session_keeps_the_slow_path);
    RUN_TEST(test_streak_just_inside_the_early_window);
    RUN_TEST(test_plug_in_errors_again_after_the_cycle_restart);
    RUN_TEST(test_replug_after_a_cycle_gets_its_own_cycle);
    RUN_TEST(test_replug_without_forget_restarts);
    RUN_TEST(test_on_claimed_ends_a_pending_streak);
    RUN_TEST(test_early_window_across_millis_wrap);
    return UNITY_END();
}
