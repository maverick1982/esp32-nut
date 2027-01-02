#include <unity.h>
#include "RecoveryRoute.h"

// US-194: usb_host_endpoint_halt() may never return on a running endpoint, so an interface
// restart is only for the case where the IN endpoint already stopped.

using RecoveryRoute::Action;
using RecoveryRoute::Cause;
using RecoveryRoute::route;

void setUp(void) {}
void tearDown(void) {}

void test_input_error_restarts_the_interface(void) {
    TEST_ASSERT_TRUE(Action::RESTART_INTERFACE == route(Cause::INPUT_ERROR, true));
}

void test_running_endpoint_cycles_the_port(void) {
    TEST_ASSERT_TRUE(Action::CYCLE_PORT == route(Cause::CONTROL_SILENT, true));
    TEST_ASSERT_TRUE(Action::CYCLE_PORT == route(Cause::INPUT_SILENT, true));
}

// A Q* transport that reads no interrupt IN: nothing to stop, the protocol is detected again
void test_without_input_endpoint_restarts_the_driver(void) {
    TEST_ASSERT_TRUE(Action::RESTART_DRIVER == route(Cause::CONTROL_SILENT, false));
    TEST_ASSERT_TRUE(Action::RESTART_DRIVER == route(Cause::INPUT_ERROR, false));
    TEST_ASSERT_TRUE(Action::RESTART_DRIVER == route(Cause::INPUT_SILENT, false));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_input_error_restarts_the_interface);
    RUN_TEST(test_running_endpoint_cycles_the_port);
    RUN_TEST(test_without_input_endpoint_restarts_the_driver);
    return UNITY_END();
}
