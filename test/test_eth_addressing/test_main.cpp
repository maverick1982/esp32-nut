#include <unity.h>
#include "EthAddressing.h"

// Address of the Ethernet netif (US-163, issue #64): none on a W5500 kept on standby,
// static or DHCP on the active link

void setUp(void) {}
void tearDown(void) {}

void test_standby_has_no_address(void) {
    TEST_ASSERT_TRUE(ethAddressing(false, false) == EthAddressing::NONE);
}

void test_standby_has_no_static_address_either(void) {
    // Same MAC as the station: the static address must never be on both interfaces
    TEST_ASSERT_TRUE(ethAddressing(false, true) == EthAddressing::NONE);
}

void test_active_link_uses_dhcp(void) {
    TEST_ASSERT_TRUE(ethAddressing(true, false) == EthAddressing::DHCP);
}

void test_active_link_uses_the_static_ip(void) {
    TEST_ASSERT_TRUE(ethAddressing(true, true) == EthAddressing::STATIC);
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_standby_has_no_address);
    RUN_TEST(test_standby_has_no_static_address_either);
    RUN_TEST(test_active_link_uses_dhcp);
    RUN_TEST(test_active_link_uses_the_static_ip);
    return UNITY_END();
}
