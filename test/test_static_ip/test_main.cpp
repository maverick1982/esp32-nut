#include <unity.h>
#include "StaticIp.h"

// Static IP of the Network page: address parsing and validation (US-162, issue #170)

static uint32_t ip4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | d;
}

// 192.168.1.50/24, gateway 192.168.1.254, DNS 1.1.1.1 and 8.8.8.8
static StaticIpConfig validConfig() {
    StaticIpConfig c;
    c.enabled = true;
    c.ip = ip4(192, 168, 1, 50);
    c.mask = ip4(255, 255, 255, 0);
    c.gateway = ip4(192, 168, 1, 254);
    c.dns1 = ip4(1, 1, 1, 1);
    c.dns2 = ip4(8, 8, 8, 8);
    return c;
}

static void assertInvalid(const StaticIpConfig& c, StaticIp::Error error, StaticIp::Field field) {
    StaticIp::Field got = StaticIp::Field::NONE;
    TEST_ASSERT_EQUAL_INT((int)error, (int)StaticIp::validate(c, got));
    TEST_ASSERT_EQUAL_INT((int)field, (int)got);
}

void setUp(void) {}
void tearDown(void) {}

void test_parse_valid_addresses(void) {
    uint32_t a = 1;
    TEST_ASSERT_TRUE(StaticIp::parse("192.168.1.50", a));
    TEST_ASSERT_EQUAL_HEX32(ip4(192, 168, 1, 50), a);
    TEST_ASSERT_TRUE(StaticIp::parse("0.0.0.0", a));
    TEST_ASSERT_EQUAL_HEX32(0, a);
    TEST_ASSERT_TRUE(StaticIp::parse("255.255.255.255", a));
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, a);
    TEST_ASSERT_TRUE(StaticIp::parse("10.0.0.1", a));
    TEST_ASSERT_EQUAL_HEX32(ip4(10, 0, 0, 1), a);
}

void test_parse_refuses_malformed_addresses(void) {
    uint32_t a = 0;
    TEST_ASSERT_FALSE(StaticIp::parse(nullptr, a));
    TEST_ASSERT_FALSE(StaticIp::parse("", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1.50.1", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1.256", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1.1000", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.01.50", a));  // leading zero: octal in some parsers
    TEST_ASSERT_FALSE(StaticIp::parse(" 192.168.1.50", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1.50 ", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.-1.50", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.+1.50", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168..50", a));
    TEST_ASSERT_FALSE(StaticIp::parse("192.168.1.", a));
    TEST_ASSERT_FALSE(StaticIp::parse("a.b.c.d", a));
}

void test_format(void) {
    TEST_ASSERT_EQUAL_STRING("192.168.1.50", StaticIp::format(ip4(192, 168, 1, 50)).c_str());
    TEST_ASSERT_EQUAL_STRING("255.255.255.0", StaticIp::format(ip4(255, 255, 255, 0)).c_str());
    TEST_ASSERT_EQUAL_STRING("", StaticIp::format(0).c_str());
}

void test_prefix_length(void) {
    TEST_ASSERT_EQUAL_INT(0, StaticIp::prefixLength(0));
    TEST_ASSERT_EQUAL_INT(1, StaticIp::prefixLength(ip4(128, 0, 0, 0)));
    TEST_ASSERT_EQUAL_INT(24, StaticIp::prefixLength(ip4(255, 255, 255, 0)));
    TEST_ASSERT_EQUAL_INT(30, StaticIp::prefixLength(ip4(255, 255, 255, 252)));
    TEST_ASSERT_EQUAL_INT(32, StaticIp::prefixLength(0xFFFFFFFF));
    TEST_ASSERT_EQUAL_INT(-1, StaticIp::prefixLength(ip4(255, 0, 255, 0)));
    TEST_ASSERT_EQUAL_INT(-1, StaticIp::prefixLength(ip4(0, 0, 0, 255)));
}

void test_valid_configurations(void) {
    StaticIpConfig c = validConfig();
    assertInvalid(c, StaticIp::Error::NONE, StaticIp::Field::NONE);
    c.dns2 = 0;  // the secondary DNS is optional
    assertInvalid(c, StaticIp::Error::NONE, StaticIp::Field::NONE);
    c.ip = ip4(10, 1, 2, 3);
    c.mask = ip4(255, 0, 0, 0);
    c.gateway = ip4(10, 0, 0, 1);
    assertInvalid(c, StaticIp::Error::NONE, StaticIp::Field::NONE);
}

void test_disabled_is_always_valid(void) {
    StaticIpConfig c;
    assertInvalid(c, StaticIp::Error::NONE, StaticIp::Field::NONE);
    c = validConfig();
    c.enabled = false;
    c.ip = 0;
    assertInvalid(c, StaticIp::Error::NONE, StaticIp::Field::NONE);
}

void test_invalid_ip(void) {
    StaticIpConfig c = validConfig();
    c.ip = 0;
    assertInvalid(c, StaticIp::Error::INVALID_IP, StaticIp::Field::IP);
    c.ip = ip4(127, 0, 0, 1);
    assertInvalid(c, StaticIp::Error::INVALID_IP, StaticIp::Field::IP);
    c.ip = ip4(224, 0, 0, 1);
    assertInvalid(c, StaticIp::Error::INVALID_IP, StaticIp::Field::IP);
    c.ip = ip4(0, 1, 2, 3);
    assertInvalid(c, StaticIp::Error::INVALID_IP, StaticIp::Field::IP);
}

void test_invalid_mask(void) {
    StaticIpConfig c = validConfig();
    c.mask = 0;
    assertInvalid(c, StaticIp::Error::INVALID_MASK, StaticIp::Field::MASK);
    c.mask = ip4(255, 0, 255, 0);
    assertInvalid(c, StaticIp::Error::INVALID_MASK, StaticIp::Field::MASK);
    c.mask = ip4(255, 255, 255, 254);  // /31: no host addresses in the rule of the spec
    assertInvalid(c, StaticIp::Error::INVALID_MASK, StaticIp::Field::MASK);
    c.mask = 0xFFFFFFFF;
    assertInvalid(c, StaticIp::Error::INVALID_MASK, StaticIp::Field::MASK);
}

void test_invalid_gateway(void) {
    StaticIpConfig c = validConfig();
    c.gateway = 0;
    assertInvalid(c, StaticIp::Error::INVALID_GATEWAY, StaticIp::Field::GATEWAY);
    c.gateway = ip4(127, 0, 0, 1);
    assertInvalid(c, StaticIp::Error::INVALID_GATEWAY, StaticIp::Field::GATEWAY);
}

void test_ip_outside_the_gateway_subnet(void) {
    StaticIpConfig c = validConfig();
    c.ip = ip4(192, 168, 2, 50);
    assertInvalid(c, StaticIp::Error::OUTSIDE_SUBNET, StaticIp::Field::IP);
}

void test_ip_is_the_network_address(void) {
    StaticIpConfig c = validConfig();
    c.ip = ip4(192, 168, 1, 0);
    assertInvalid(c, StaticIp::Error::NETWORK_ADDRESS, StaticIp::Field::IP);
}

void test_ip_is_the_broadcast_address(void) {
    StaticIpConfig c = validConfig();
    c.ip = ip4(192, 168, 1, 255);
    assertInvalid(c, StaticIp::Error::BROADCAST_ADDRESS, StaticIp::Field::IP);
}

void test_ip_same_as_gateway(void) {
    StaticIpConfig c = validConfig();
    c.ip = c.gateway;
    assertInvalid(c, StaticIp::Error::SAME_AS_GATEWAY, StaticIp::Field::IP);
}

void test_gateway_is_the_network_or_broadcast_address(void) {
    StaticIpConfig c = validConfig();
    c.gateway = ip4(192, 168, 1, 0);
    assertInvalid(c, StaticIp::Error::INVALID_GATEWAY, StaticIp::Field::GATEWAY);
    c.gateway = ip4(192, 168, 1, 255);
    assertInvalid(c, StaticIp::Error::INVALID_GATEWAY, StaticIp::Field::GATEWAY);
}

void test_invalid_dns(void) {
    StaticIpConfig c = validConfig();
    c.dns1 = 0;
    assertInvalid(c, StaticIp::Error::INVALID_DNS1, StaticIp::Field::DNS1);
    c.dns1 = ip4(255, 255, 255, 255);
    assertInvalid(c, StaticIp::Error::INVALID_DNS1, StaticIp::Field::DNS1);
    c = validConfig();
    c.dns2 = ip4(239, 1, 1, 1);
    assertInvalid(c, StaticIp::Error::INVALID_DNS2, StaticIp::Field::DNS2);
}

void test_field_names(void) {
    TEST_ASSERT_EQUAL_STRING("", StaticIp::fieldName(StaticIp::Field::NONE));
    TEST_ASSERT_EQUAL_STRING("ip", StaticIp::fieldName(StaticIp::Field::IP));
    TEST_ASSERT_EQUAL_STRING("mask", StaticIp::fieldName(StaticIp::Field::MASK));
    TEST_ASSERT_EQUAL_STRING("gateway", StaticIp::fieldName(StaticIp::Field::GATEWAY));
    TEST_ASSERT_EQUAL_STRING("dns1", StaticIp::fieldName(StaticIp::Field::DNS1));
    TEST_ASSERT_EQUAL_STRING("dns2", StaticIp::fieldName(StaticIp::Field::DNS2));
}

void test_error_messages(void) {
    TEST_ASSERT_EQUAL_STRING("", StaticIp::errorMessage(StaticIp::Error::NONE));
    TEST_ASSERT_EQUAL_STRING("Invalid IP address", StaticIp::errorMessage(StaticIp::Error::INVALID_IP));
    TEST_ASSERT_EQUAL_STRING("Invalid subnet mask: use a contiguous mask from /1 (128.0.0.0) to /30 (255.255.255.252)",
                             StaticIp::errorMessage(StaticIp::Error::INVALID_MASK));
    TEST_ASSERT_EQUAL_STRING("Invalid gateway", StaticIp::errorMessage(StaticIp::Error::INVALID_GATEWAY));
    TEST_ASSERT_EQUAL_STRING("The IP address must be in the same subnet as the gateway",
                             StaticIp::errorMessage(StaticIp::Error::OUTSIDE_SUBNET));
    TEST_ASSERT_EQUAL_STRING("The IP address cannot be the network address",
                             StaticIp::errorMessage(StaticIp::Error::NETWORK_ADDRESS));
    TEST_ASSERT_EQUAL_STRING("The IP address cannot be the broadcast address",
                             StaticIp::errorMessage(StaticIp::Error::BROADCAST_ADDRESS));
    TEST_ASSERT_EQUAL_STRING("The IP address cannot be the same as the gateway",
                             StaticIp::errorMessage(StaticIp::Error::SAME_AS_GATEWAY));
    TEST_ASSERT_EQUAL_STRING("Invalid primary DNS server", StaticIp::errorMessage(StaticIp::Error::INVALID_DNS1));
    TEST_ASSERT_EQUAL_STRING("Invalid secondary DNS server", StaticIp::errorMessage(StaticIp::Error::INVALID_DNS2));
}

void test_equality(void) {
    StaticIpConfig a = validConfig();
    StaticIpConfig b = validConfig();
    TEST_ASSERT_TRUE(a == b);
    b.dns2 = 0;
    TEST_ASSERT_TRUE(a != b);
    b = validConfig();
    b.enabled = false;
    TEST_ASSERT_TRUE(a != b);
}

// Text of the "[NETWORK] Static IP ..." line, the same on Wi-Fi and Ethernet (US-163)
void test_describe_with_two_dns(void) {
    TEST_ASSERT_EQUAL_STRING("192.168.1.50/24, gateway 192.168.1.254, DNS 1.1.1.1, 8.8.8.8",
                             StaticIp::describe(validConfig()).c_str());
}

void test_describe_without_dns2(void) {
    StaticIpConfig c = validConfig();
    c.dns2 = 0;
    TEST_ASSERT_EQUAL_STRING("192.168.1.50/24, gateway 192.168.1.254, DNS 1.1.1.1", StaticIp::describe(c).c_str());
}

void test_describe_other_prefix(void) {
    StaticIpConfig c = validConfig();
    c.ip = ip4(10, 0, 0, 50);
    c.mask = ip4(255, 0, 0, 0);
    c.gateway = ip4(10, 0, 0, 1);
    c.dns2 = 0;
    TEST_ASSERT_EQUAL_STRING("10.0.0.50/8, gateway 10.0.0.1, DNS 1.1.1.1", StaticIp::describe(c).c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_valid_addresses);
    RUN_TEST(test_parse_refuses_malformed_addresses);
    RUN_TEST(test_format);
    RUN_TEST(test_prefix_length);
    RUN_TEST(test_valid_configurations);
    RUN_TEST(test_disabled_is_always_valid);
    RUN_TEST(test_invalid_ip);
    RUN_TEST(test_invalid_mask);
    RUN_TEST(test_invalid_gateway);
    RUN_TEST(test_ip_outside_the_gateway_subnet);
    RUN_TEST(test_ip_is_the_network_address);
    RUN_TEST(test_ip_is_the_broadcast_address);
    RUN_TEST(test_ip_same_as_gateway);
    RUN_TEST(test_gateway_is_the_network_or_broadcast_address);
    RUN_TEST(test_invalid_dns);
    RUN_TEST(test_field_names);
    RUN_TEST(test_error_messages);
    RUN_TEST(test_equality);
    RUN_TEST(test_describe_with_two_dns);
    RUN_TEST(test_describe_without_dns2);
    RUN_TEST(test_describe_other_prefix);
    return UNITY_END();
}
