#include <unity.h>
#include "StuckCancelPolicy.h"

// US-157 (issues #78 and #120): a stuck control transfer is first canceled on EP0; the
// US-122 port power cycle stays as the fallback.

typedef StuckCancelPolicy::Decision D;
typedef StuckCancelPolicy P;

void setUp(void) {}
void tearDown(void) {}

void test_first_stuck_cancels_on_ep0(void) {
    StuckCancelPolicy p;
    TEST_ASSERT_FALSE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(0, p.cancelsSinceBoot());
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(190000, true));
    TEST_ASSERT_TRUE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(1, p.cancelsSinceBoot());
}

void test_stuck_within_settle_waits(void) {
    StuckCancelPolicy p;
    p.onStuck(1000, true);
    TEST_ASSERT_TRUE(D::WAIT == p.onStuck(1000, true));
    TEST_ASSERT_TRUE(D::WAIT == p.onStuck(1000 + P::SETTLE_MS - 1, true));
    TEST_ASSERT_TRUE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(1, p.cancelsSinceBoot());
}

void test_stuck_again_after_settle_cycles_port(void) {
    StuckCancelPolicy p;
    p.onStuck(1000, true);
    TEST_ASSERT_TRUE(D::PORT_CYCLE == p.onStuck(1000 + P::SETTLE_MS, true));
    TEST_ASSERT_FALSE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(1, p.cancelsSinceBoot());

    StuckCancelPolicy q;
    q.onStuck(1000, true);
    TEST_ASSERT_TRUE(D::PORT_CYCLE == q.onStuck(1000 + 30000, true));
    TEST_ASSERT_FALSE(q.pending());
}

void test_proven_reports_elapsed_only_after_cancel(void) {
    StuckCancelPolicy p;
    uint32_t ms = 12345;
    TEST_ASSERT_FALSE(p.onProven(500, ms));
    TEST_ASSERT_EQUAL_UINT32(12345, ms); // untouched
    p.onStuck(1000, true);
    TEST_ASSERT_TRUE(p.onProven(1420, ms));
    TEST_ASSERT_EQUAL_UINT32(420, ms);
    TEST_ASSERT_FALSE(p.pending());
    // Once per cancel
    TEST_ASSERT_FALSE(p.onProven(1500, ms));
}

void test_proven_allows_next_cancel(void) {
    StuckCancelPolicy p;
    uint32_t ms;
    p.onStuck(1000, true);
    p.onProven(1200, ms);
    // Even right after the proof: a new stuck transfer gets a new cancel
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(1300, true));
    TEST_ASSERT_EQUAL_UINT32(2, p.cancelsSinceBoot());
}

void test_window_limit_and_slide(void) {
    StuckCancelPolicy p;
    uint32_t ms;
    const uint32_t t0 = 50000, step = 60000; // 12 cancels in 11 minutes
    for (uint8_t i = 0; i < P::MAX_CANCELS_PER_WINDOW; i++) {
        TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(t0 + i * step, true));
        TEST_ASSERT_TRUE(p.onProven(t0 + i * step + 300, ms));
    }
    const uint32_t t13 = t0 + P::MAX_CANCELS_PER_WINDOW * step;
    TEST_ASSERT_TRUE(D::PORT_CYCLE == p.onStuck(t13, true));
    TEST_ASSERT_FALSE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(P::MAX_CANCELS_PER_WINDOW, p.cancelsSinceBoot());
    // Just before the oldest leaves the window: still the port cycle
    TEST_ASSERT_TRUE(D::PORT_CYCLE == p.onStuck(t0 + P::WINDOW_MS - 1, true));
    // One hour after the oldest: cancel again
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(t0 + P::WINDOW_MS, true));
    TEST_ASSERT_EQUAL_UINT32(P::MAX_CANCELS_PER_WINDOW + 1, p.cancelsSinceBoot());
}

void test_unavailable_cycles_port_without_state(void) {
    StuckCancelPolicy p;
    TEST_ASSERT_TRUE(D::PORT_CYCLE == p.onStuck(1000, false));
    TEST_ASSERT_FALSE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(0, p.cancelsSinceBoot());
    // Pending is not touched either
    p.onStuck(2000, true);
    TEST_ASSERT_TRUE(D::PORT_CYCLE == p.onStuck(2100, false));
    TEST_ASSERT_TRUE(p.pending());
    TEST_ASSERT_EQUAL_UINT32(1, p.cancelsSinceBoot());
}

void test_clear_pending_allows_cancel(void) {
    StuckCancelPolicy p;
    p.onStuck(1000, true);
    p.clearPending();
    TEST_ASSERT_FALSE(p.pending());
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(1100, true));
    TEST_ASSERT_EQUAL_UINT32(2, p.cancelsSinceBoot());
}

void test_millis_wrap(void) {
    StuckCancelPolicy p;
    uint32_t ms;
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == p.onStuck(0xFFFFFF00u, true));
    // 0x200 ms later, across the wrap: still within SETTLE_MS -> WAIT
    TEST_ASSERT_TRUE(D::WAIT == p.onStuck(0x00000100u, true));
    TEST_ASSERT_TRUE(p.onProven(0x00000100u, ms));
    TEST_ASSERT_EQUAL_UINT32(0x200, ms);

    StuckCancelPolicy q;
    q.onStuck(0xFFFFFF00u, true);
    // 0xFFFFFF00 + 1000 ms wraps around: the settle time is over
    TEST_ASSERT_TRUE(D::PORT_CYCLE == q.onStuck(0xFFFFFF00u + P::SETTLE_MS, true));

    // Window across the wrap
    StuckCancelPolicy w;
    const uint32_t start = 0xFFFFFFFFu - 5 * 60000u;
    for (uint8_t i = 0; i < P::MAX_CANCELS_PER_WINDOW; i++) {
        TEST_ASSERT_TRUE(D::CANCEL_EP0 == w.onStuck(start + i * 60000u, true));
        w.onProven(start + i * 60000u + 100, ms);
    }
    TEST_ASSERT_TRUE(D::PORT_CYCLE == w.onStuck(start + 12 * 60000u, true));
    TEST_ASSERT_TRUE(D::CANCEL_EP0 == w.onStuck(start + P::WINDOW_MS, true));
}

void test_cancels_since_boot_saturates_only_on_cancel(void) {
    StuckCancelPolicy p;
    uint32_t ms;
    uint32_t t = 0;
    for (uint8_t i = 0; i < 5; i++) {
        p.onStuck(t, true);
        p.onProven(t + 200, ms);
        t += P::WINDOW_MS; // never hits the window limit
    }
    p.onStuck(t, false);
    TEST_ASSERT_EQUAL_UINT32(5, p.cancelsSinceBoot());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_first_stuck_cancels_on_ep0);
    RUN_TEST(test_stuck_within_settle_waits);
    RUN_TEST(test_stuck_again_after_settle_cycles_port);
    RUN_TEST(test_proven_reports_elapsed_only_after_cancel);
    RUN_TEST(test_proven_allows_next_cancel);
    RUN_TEST(test_window_limit_and_slide);
    RUN_TEST(test_unavailable_cycles_port_without_state);
    RUN_TEST(test_clear_pending_allows_cancel);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_cancels_since_boot_saturates_only_on_cancel);
    return UNITY_END();
}
