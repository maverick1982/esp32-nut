#include <unity.h>
#include <string.h>
#include "CoprocessorVerdict.h"

// ADR 0016 section 2: whether the Wi-Fi coprocessor answered at boot. hostedInitWiFi() returns
// true once ESP-Hosted reconfigures its transport, also with no coprocessor at all (test of
// josch0 on a P4-NANO with the C6 clock moved, PR #167, 2026-12-08): only a reply to a first
// request proves the link

void setUp(void) {}
void tearDown(void) {}

static CoprocessorSteps allOk() {
    CoprocessorSteps s;
    s.pins_ok = true;
    s.task_started = true;
    s.timed_out = false;
    s.init_ok = true;
    s.request_ok = true;
    s.timeout_ms = 10000;
    return s;
}

void test_reply_to_the_first_request_means_answered(void) {
    const CoprocessorVerdict v = CoprocessorVerdict::decide(allOk());
    TEST_ASSERT_TRUE(v.answered);
    TEST_ASSERT_EQUAL_STRING("", v.reason);
}

// The case of the log of 2026-12-08: ESP-Hosted started, nothing on the other side
void test_started_without_a_reply_is_not_answered(void) {
    CoprocessorSteps s = allOk();
    s.request_ok = false;
    const CoprocessorVerdict v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_FALSE(v.answered);
    TEST_ASSERT_EQUAL_STRING("no reply to the first request", v.reason);
}

void test_esp_hosted_not_started(void) {
    CoprocessorSteps s = allOk();
    s.init_ok = false;
    s.request_ok = false;
    const CoprocessorVerdict v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_FALSE(v.answered);
    TEST_ASSERT_EQUAL_STRING("ESP-Hosted did not start", v.reason);
}

void test_no_answer_in_time(void) {
    CoprocessorSteps s = allOk();
    s.timed_out = true;
    s.init_ok = false;
    s.request_ok = false;
    const CoprocessorVerdict v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_FALSE(v.answered);
    TEST_ASSERT_EQUAL_STRING("no answer within 10 s", v.reason);
}

void test_pins_and_task(void) {
    CoprocessorSteps s = allOk();
    s.pins_ok = false;
    CoprocessorVerdict v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_FALSE(v.answered);
    TEST_ASSERT_EQUAL_STRING("SDIO pins refused by the Wi-Fi library", v.reason);
    s = allOk();
    s.task_started = false;
    v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_FALSE(v.answered);
    TEST_ASSERT_EQUAL_STRING("no memory for the start of the coprocessor", v.reason);
}

// The reason goes to WifiCoprocessorStatus::error (64 bytes) and the board page
void test_reasons_fit_the_status(void) {
    CoprocessorSteps s = allOk();
    s.timed_out = true;
    s.timeout_ms = 4000000000u;
    const CoprocessorVerdict v = CoprocessorVerdict::decide(s);
    TEST_ASSERT_TRUE(strlen(v.reason) < 64);
    TEST_ASSERT_EQUAL_UINT32(64, sizeof(v.reason));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_reply_to_the_first_request_means_answered);
    RUN_TEST(test_started_without_a_reply_is_not_answered);
    RUN_TEST(test_esp_hosted_not_started);
    RUN_TEST(test_no_answer_in_time);
    RUN_TEST(test_pins_and_task);
    RUN_TEST(test_reasons_fit_the_status);
    return UNITY_END();
}
