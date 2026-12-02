#include <unity.h>
#include "PortPowerOffGuard.h"

// US-159 (issue #120): a refused power off of the root port is accepted and classified,
// never tried again (a second POWER_OFF in RECOVERY makes root_port_recycle() abort).

using namespace PortPowerOffGuard;

void setUp(void) {}
void tearDown(void) {}

void test_constants_match_esp_idf_hcd_h(void) {
    TEST_ASSERT_EQUAL_INT(1, CMD_POWER_OFF);
    TEST_ASSERT_EQUAL_INT(0, HCD_STATE_NOT_POWERED);
    TEST_ASSERT_EQUAL_INT(1, HCD_STATE_DISCONNECTED);
    TEST_ASSERT_EQUAL_INT(2, HCD_STATE_DISABLED);
    TEST_ASSERT_EQUAL_INT(3, HCD_STATE_RESETTING);
    TEST_ASSERT_EQUAL_INT(4, HCD_STATE_SUSPENDED);
    TEST_ASSERT_EQUAL_INT(5, HCD_STATE_RESUMING);
    TEST_ASSERT_EQUAL_INT(6, HCD_STATE_ENABLED);
    TEST_ASSERT_EQUAL_INT(7, HCD_STATE_RECOVERY);
}

void test_accepted_is_none_in_every_state(void) {
    for (int s = HCD_STATE_NOT_POWERED; s <= HCD_STATE_RECOVERY; s++) {
        TEST_ASSERT_TRUE(Refusal::NONE == classify(true, s));
    }
}

void test_refused_already_off(void) {
    TEST_ASSERT_TRUE(Refusal::ALREADY_OFF == classify(false, HCD_STATE_NOT_POWERED));
}

void test_refused_in_recovery(void) {
    TEST_ASSERT_TRUE(Refusal::RECOVERY == classify(false, HCD_STATE_RECOVERY));
}

void test_refused_with_a_powered_port_is_a_pending_event(void) {
    const int states[] = { HCD_STATE_DISCONNECTED, HCD_STATE_DISABLED, HCD_STATE_RESETTING,
                           HCD_STATE_SUSPENDED, HCD_STATE_RESUMING, HCD_STATE_ENABLED };
    for (int s : states) {
        TEST_ASSERT_TRUE(Refusal::PENDING_EVENT == classify(false, s));
    }
}

void test_unknown_state_is_a_pending_event(void) {
    TEST_ASSERT_TRUE(Refusal::PENDING_EVENT == classify(false, 42));
    TEST_ASSERT_TRUE(Refusal::PENDING_EVENT == classify(false, -1));
}

void test_names_and_explanations(void) {
    TEST_ASSERT_EQUAL_STRING("none", refusalName(Refusal::NONE));
    TEST_ASSERT_EQUAL_STRING("NOT_POWERED", refusalName(Refusal::ALREADY_OFF));
    TEST_ASSERT_EQUAL_STRING("RECOVERY", refusalName(Refusal::RECOVERY));
    TEST_ASSERT_EQUAL_STRING("pending event", refusalName(Refusal::PENDING_EVENT));
    TEST_ASSERT_EQUAL_STRING("", refusalExplanation(Refusal::NONE));
    TEST_ASSERT_EQUAL_STRING("the port was already off", refusalExplanation(Refusal::ALREADY_OFF));
    TEST_ASSERT_EQUAL_STRING("the USB stack completes the disconnection",
                             refusalExplanation(Refusal::RECOVERY));
    TEST_ASSERT_EQUAL_STRING("a port event is pending, the USB stack handles it first",
                             refusalExplanation(Refusal::PENDING_EVENT));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_constants_match_esp_idf_hcd_h);
    RUN_TEST(test_accepted_is_none_in_every_state);
    RUN_TEST(test_refused_already_off);
    RUN_TEST(test_refused_in_recovery);
    RUN_TEST(test_refused_with_a_powered_port_is_a_pending_event);
    RUN_TEST(test_unknown_state_is_a_pending_event);
    RUN_TEST(test_names_and_explanations);
    return UNITY_END();
}
