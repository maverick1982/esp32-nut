#include <unity.h>
#include "NetBootPlan.h"

// Boot network decisions for boards with and without Wi-Fi (US-090, ADR 0010 §3)

static const BoardCaps WIFI_ONLY = { true, false };
static const BoardCaps ETHERNET_ONLY = { false, true };
static const BoardCaps NO_NETWORK = { false, false };

void setUp(void) {}
void tearDown(void) {}

void test_wifi_valid_config_starts_station(void) {
    NetBootPlan p = planNetwork(WIFI_ONLY, true, false);
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_FALSE(p.captive_portal);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
    TEST_ASSERT_FALSE(p.recovery_window);
}

void test_wifi_double_reset_starts_ap_with_timeout(void) {
    // PDR 0001 D7: a normal mode to go back to, so the AP closes after 10 idle minutes
    NetBootPlan p = planNetwork(WIFI_ONLY, true, true);
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.captive_portal);
    TEST_ASSERT_TRUE(p.ap_idle_timeout);
    TEST_ASSERT_FALSE(p.recovery_window);
}

void test_wifi_invalid_config_starts_ap_without_timeout(void) {
    NetBootPlan p = planNetwork(WIFI_ONLY, false, false);
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.captive_portal);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);

    // Double reset without a valid configuration: still nothing to go back to
    p = planNetwork(WIFI_ONLY, false, true);
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
}

void test_no_wifi_never_starts_ap(void) {
    for (int valid = 0; valid < 2; valid++) {
        for (int manual = 0; manual < 2; manual++) {
            NetBootPlan p = planNetwork(ETHERNET_ONLY, valid, manual);
            TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
            TEST_ASSERT_FALSE(p.captive_portal);
            TEST_ASSERT_FALSE(p.ap_idle_timeout);
        }
    }
}

void test_no_wifi_double_reset_asks_recovery_window(void) {
    // PDR 0002 D5: the double reset opens the credential recovery window (US-091)
    TEST_ASSERT_TRUE(planNetwork(ETHERNET_ONLY, true, true).recovery_window);
    TEST_ASSERT_FALSE(planNetwork(ETHERNET_ONLY, true, false).recovery_window);
}

void test_board_without_links(void) {
    NetBootPlan p = planNetwork(NO_NETWORK, true, false);
    TEST_ASSERT_TRUE(p.link == BootLink::NONE);
    TEST_ASSERT_FALSE(p.captive_portal);
}

void test_default_config_only_without_wifi(void) {
    // US-092: no setup page without Wi-Fi, so the defaults are saved and the board joins
    // the network; with Wi-Fi the access point asks for the configuration as before
    TEST_ASSERT_TRUE(planNetwork(ETHERNET_ONLY, false, false).default_config);
    TEST_ASSERT_TRUE(planNetwork(ETHERNET_ONLY, false, true).default_config);
    TEST_ASSERT_FALSE(planNetwork(ETHERNET_ONLY, true, false).default_config);
    TEST_ASSERT_FALSE(planNetwork(ETHERNET_ONLY, true, true).default_config);
    for (int valid = 0; valid < 2; valid++) {
        for (int manual = 0; manual < 2; manual++) {
            TEST_ASSERT_FALSE(planNetwork(WIFI_ONLY, valid, manual).default_config);
        }
    }
}

// --- US-126: W5500 on a Wi-Fi board ---

static NetBootInput s3(bool spi_eth, bool config_valid, bool ssid_set, bool manual) {
    const NetBootInput in = { true, false, spi_eth, config_valid, ssid_set, manual, NetworkMode::AUTO };
    return in;
}

void test_w5500_with_valid_config_tries_ethernet_then_station(void) {
    NetBootPlan p = planNetwork(s3(true, true, true, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_STATION);
    TEST_ASSERT_FALSE(p.default_config);
    TEST_ASSERT_FALSE(p.captive_portal);
    TEST_ASSERT_FALSE(p.recovery_window);
}

void test_w5500_without_config_tries_ethernet_then_ap(void) {
    NetBootPlan p = planNetwork(s3(true, false, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.default_config);

    // A valid configuration without a Wi-Fi network has no station to fall back to
    p = planNetwork(s3(true, true, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.default_config);
}

void test_w5500_double_reset_starts_ap(void) {
    NetBootPlan p = planNetwork(s3(true, true, true, true));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.captive_portal);
    TEST_ASSERT_TRUE(p.ap_idle_timeout);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);

    p = planNetwork(s3(true, false, false, true));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
}

void test_valid_config_without_ssid_and_without_w5500_starts_ap(void) {
    NetBootPlan p = planNetwork(s3(false, true, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.captive_portal);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
}

void test_without_w5500_the_plan_has_no_fallback(void) {
    for (int valid = 0; valid < 2; valid++) {
        for (int manual = 0; manual < 2; manual++) {
            TEST_ASSERT_TRUE(planNetwork(WIFI_ONLY, valid, manual).fallback == BootLink::NONE);
            TEST_ASSERT_TRUE(planNetwork(ETHERNET_ONLY, valid, manual).fallback == BootLink::NONE);
        }
    }
}

void test_fallback_to_ap_has_captive_portal_and_no_timeout(void) {
    NetBootPlan p = fallbackPlan(planNetwork(s3(true, false, false, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.captive_portal);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
    TEST_ASSERT_FALSE(p.default_config);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
}

void test_fallback_to_station_has_no_portal(void) {
    NetBootPlan p = fallbackPlan(planNetwork(s3(true, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_FALSE(p.captive_portal);
    TEST_ASSERT_FALSE(p.ap_idle_timeout);
    TEST_ASSERT_FALSE(p.default_config);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
}

void test_boards_without_wifi_ignore_the_w5500_input(void) {
    for (int valid = 0; valid < 2; valid++) {
        for (int manual = 0; manual < 2; manual++) {
            const NetBootInput in = { false, true, true, (bool)valid, (bool)valid, (bool)manual };
            NetBootPlan p = planNetwork(in);
            NetBootPlan old = planNetwork(ETHERNET_ONLY, valid, manual);
            TEST_ASSERT_TRUE(p.link == old.link);
            TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
            TEST_ASSERT_EQUAL(old.recovery_window, p.recovery_window);
            TEST_ASSERT_EQUAL(old.default_config, p.default_config);
            TEST_ASSERT_FALSE(p.captive_portal);
        }
    }
}

// --- US-127: link mode (Wi-Fi / Ethernet / Automatic) ---

static const NetworkMode MODES[3] = { NetworkMode::AUTO, NetworkMode::ETHERNET, NetworkMode::WIFI };
static const EthProbeOutcome OUTCOMES[5] = { EthProbeOutcome::WAITING, EthProbeOutcome::CONNECTED,
                                             EthProbeOutcome::NO_CHIP, EthProbeOutcome::NO_LINK,
                                             EthProbeOutcome::NO_IP };

static NetBootInput s3m(NetworkMode mode, bool config_valid, bool ssid_set, bool manual) {
    NetBootInput in = s3(true, config_valid, ssid_set, manual);
    in.mode = mode;
    return in;
}

static bool samePlan(const NetBootPlan& a, const NetBootPlan& b) {
    return a.link == b.link && a.captive_portal == b.captive_portal && a.ap_idle_timeout == b.ap_idle_timeout &&
           a.recovery_window == b.recovery_window && a.default_config == b.default_config &&
           a.fallback == b.fallback && a.auto_switch == b.auto_switch &&
           a.fallback_on_no_link == b.fallback_on_no_link;
}

void test_auto_with_wifi_configured_switches_while_running(void) {
    NetBootPlan p = planNetwork(s3m(NetworkMode::AUTO, true, true, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.fallback_on_no_link);
    TEST_ASSERT_TRUE(p.auto_switch);
    TEST_ASSERT_FALSE(p.default_config);
}

void test_auto_without_ssid_falls_back_to_ap_without_switching(void) {
    // Never to or from the access point
    NetBootPlan p = planNetwork(s3m(NetworkMode::AUTO, true, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.fallback_on_no_link);
    TEST_ASSERT_FALSE(p.auto_switch);

    p = planNetwork(s3m(NetworkMode::AUTO, false, false, false));
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.default_config);
    TEST_ASSERT_FALSE(p.auto_switch);
}

void test_ethernet_mode_stays_on_the_cable(void) {
    NetBootPlan p = planNetwork(s3m(NetworkMode::ETHERNET, true, true, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_STATION);  // only for a silent module
    TEST_ASSERT_FALSE(p.fallback_on_no_link);
    TEST_ASSERT_FALSE(p.auto_switch);

    p = planNetwork(s3m(NetworkMode::ETHERNET, false, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.default_config);
    TEST_ASSERT_FALSE(p.fallback_on_no_link);
    TEST_ASSERT_FALSE(p.auto_switch);
}

void test_wifi_mode_ignores_the_w5500(void) {
    for (int valid = 0; valid < 2; valid++) {
        for (int ssid = 0; ssid < 2; ssid++) {
            for (int manual = 0; manual < 2; manual++) {
                NetBootPlan p = planNetwork(s3m(NetworkMode::WIFI, valid, ssid, manual));
                NetBootPlan without = planNetwork(s3(false, valid, ssid, manual));
                TEST_ASSERT_TRUE(samePlan(p, without));
                TEST_ASSERT_TRUE(p.link != BootLink::ETHERNET);
                TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
                TEST_ASSERT_FALSE(p.auto_switch);
            }
        }
    }
    TEST_ASSERT_TRUE(planNetwork(s3m(NetworkMode::WIFI, true, true, false)).link == BootLink::WIFI_STATION);
}

void test_double_reset_starts_ap_in_every_mode(void) {
    for (int m = 0; m < 3; m++) {
        NetBootPlan p = planNetwork(s3m(MODES[m], true, true, true));
        TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
        TEST_ASSERT_TRUE(p.captive_portal);
        TEST_ASSERT_TRUE(p.ap_idle_timeout);
        TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
        TEST_ASSERT_FALSE(p.auto_switch);
    }
}

void test_needs_fallback_for_every_mode_and_outcome(void) {
    // expected[mode][outcome]: AUTO, ETHERNET, WIFI x WAITING, CONNECTED, NO_CHIP, NO_LINK, NO_IP
    static const bool expected[3][5] = {
        { false, false, true, true, true },
        { false, false, true, false, false },
        { false, false, false, false, false },  // no fallback: the W5500 is not used
    };
    for (int m = 0; m < 3; m++) {
        const NetBootPlan p = planNetwork(s3m(MODES[m], true, true, false));
        for (int o = 0; o < 5; o++) {
            TEST_ASSERT_EQUAL_MESSAGE(expected[m][o], needsFallback(p, OUTCOMES[o]), "mode x outcome");
        }
    }
    // Same rules towards the access point (no Wi-Fi configured)
    const NetBootPlan eth_ap = planNetwork(s3m(NetworkMode::ETHERNET, false, false, false));
    TEST_ASSERT_TRUE(needsFallback(eth_ap, EthProbeOutcome::NO_CHIP));
    TEST_ASSERT_FALSE(needsFallback(eth_ap, EthProbeOutcome::NO_LINK));
    const NetBootPlan auto_ap = planNetwork(s3m(NetworkMode::AUTO, false, false, false));
    TEST_ASSERT_TRUE(needsFallback(auto_ap, EthProbeOutcome::NO_IP));
}

void test_fallback_plan_keeps_auto_switch_only_towards_the_station(void) {
    NetBootPlan p = fallbackPlan(planNetwork(s3m(NetworkMode::AUTO, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.auto_switch);
    TEST_ASSERT_FALSE(p.fallback_on_no_link);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);

    p = fallbackPlan(planNetwork(s3m(NetworkMode::AUTO, true, false, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.auto_switch);
    TEST_ASSERT_FALSE(p.fallback_on_no_link);

    p = fallbackPlan(planNetwork(s3m(NetworkMode::ETHERNET, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_FALSE(p.auto_switch);
}

void test_boards_without_wifi_ignore_the_mode(void) {
    for (int m = 0; m < 3; m++) {
        for (int valid = 0; valid < 2; valid++) {
            for (int manual = 0; manual < 2; manual++) {
                const NetBootInput in = { false, true, true, (bool)valid, (bool)valid, (bool)manual, MODES[m] };
                const NetBootPlan p = planNetwork(in);
                TEST_ASSERT_TRUE(samePlan(p, planNetwork(ETHERNET_ONLY, valid, manual)));
                TEST_ASSERT_FALSE(p.auto_switch);
                TEST_ASSERT_FALSE(needsFallback(p, EthProbeOutcome::NO_CHIP));
                TEST_ASSERT_FALSE(needsFallback(p, EthProbeOutcome::NO_LINK));
            }
        }
    }
}

// --- Static IP of the station (US-162) and of Ethernet (US-163) ---

static NetBootInput withStaticIp(NetBootInput in) {
    in.static_ip = true;
    return in;
}

void test_station_uses_the_static_ip(void) {
    NetBootPlan p = planNetwork(withStaticIp(s3(false, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.static_ip);
}

void test_double_reset_ignores_the_static_ip(void) {
    // The access point of the double reset: the saved static IP stays, but is not used
    NetBootPlan p = planNetwork(withStaticIp(s3(false, true, true, true)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.static_ip);
    p = planNetwork(withStaticIp(s3m(NetworkMode::AUTO, true, true, true)));
    TEST_ASSERT_FALSE(p.static_ip);
}

void test_invalid_config_ignores_the_static_ip(void) {
    NetBootPlan p = planNetwork(withStaticIp(s3(false, false, false, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.static_ip);
}

void test_w5500_uses_the_static_ip_and_its_ap_fallback_does_not(void) {
    NetBootPlan p = planNetwork(withStaticIp(s3m(NetworkMode::AUTO, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.static_ip);
    // Fallback to the access point (US-163): Ethernet uses the static IP, the access point
    // it falls back to does not
    p = planNetwork(withStaticIp(s3m(NetworkMode::AUTO, true, false, false)));
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_TRUE(p.static_ip);
    TEST_ASSERT_FALSE(fallbackPlan(p).static_ip);
}

void test_w5500_ethernet_mode_uses_the_static_ip(void) {
    NetBootPlan p = planNetwork(withStaticIp(s3m(NetworkMode::ETHERNET, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.static_ip);
    // Wi-Fi mode: the W5500 is not used, the station is
    p = planNetwork(withStaticIp(s3m(NetworkMode::WIFI, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.static_ip);
}

void test_fallback_plan_keeps_the_static_ip_only_towards_the_station(void) {
    NetBootPlan p = fallbackPlan(planNetwork(withStaticIp(s3m(NetworkMode::AUTO, true, true, false))));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.static_ip);
    NetBootPlan ap = planNetwork(withStaticIp(s3m(NetworkMode::AUTO, true, true, false)));
    ap.fallback = BootLink::WIFI_ACCESS_POINT;
    TEST_ASSERT_FALSE(fallbackPlan(ap).static_ip);
}

void test_boards_without_wifi_use_the_static_ip_on_ethernet(void) {
    NetBootInput in = { false, true, false, true, true, false, NetworkMode::AUTO };
    in.static_ip = true;
    NetBootPlan p = planNetwork(in);
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.static_ip);
    // Without a valid configuration too: the default one is saved, the address stays (US-092)
    in.config_valid = false;
    TEST_ASSERT_TRUE(planNetwork(in).static_ip);
}

void test_double_reset_without_wifi_uses_dhcp(void) {
    // US-091: the session with the recovery window uses DHCP; the saved values stay
    NetBootInput in = { false, true, false, true, true, true, NetworkMode::AUTO };
    in.static_ip = true;
    NetBootPlan p = planNetwork(in);
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.recovery_window);
    TEST_ASSERT_FALSE(p.static_ip);
}

void test_board_without_network_never_uses_the_static_ip(void) {
    NetBootInput in = { false, false, false, true, true, false, NetworkMode::AUTO };
    in.static_ip = true;
    TEST_ASSERT_FALSE(planNetwork(in).static_ip);
}

void test_links_that_use_the_static_ip(void) {
    // The one configuration of the session goes to the station and to Ethernet, also when
    // the automatic switch moves between them (US-163); never to the access point
    TEST_ASSERT_TRUE(linkUsesStaticIp(true, BootLink::WIFI_STATION));
    TEST_ASSERT_TRUE(linkUsesStaticIp(true, BootLink::ETHERNET));
    TEST_ASSERT_FALSE(linkUsesStaticIp(true, BootLink::WIFI_ACCESS_POINT));
    TEST_ASSERT_FALSE(linkUsesStaticIp(true, BootLink::NONE));
    TEST_ASSERT_FALSE(linkUsesStaticIp(false, BootLink::WIFI_STATION));
    TEST_ASSERT_FALSE(linkUsesStaticIp(false, BootLink::ETHERNET));
}

void test_without_static_ip_the_flag_stays_off(void) {
    TEST_ASSERT_FALSE(planNetwork(s3(false, true, true, false)).static_ip);
    TEST_ASSERT_FALSE(planNetwork(s3m(NetworkMode::AUTO, true, true, false)).static_ip);
    TEST_ASSERT_FALSE(fallbackPlan(planNetwork(s3m(NetworkMode::AUTO, true, true, false))).static_ip);
    const NetBootInput p4 = { false, true, false, true, true, false, NetworkMode::AUTO };
    TEST_ASSERT_FALSE(planNetwork(p4).static_ip);
}

// --- ADR 0016: a board with its own Ethernet port and Wi-Fi (P4 with a coprocessor) ---

static NetBootInput both(NetworkMode mode, bool config_valid, bool ssid_set, bool manual) {
    const NetBootInput in = { true, true, false, config_valid, ssid_set, manual, mode };
    return in;
}

// The port takes the place of the W5500: the same plan in every mode and state
void test_builtin_port_plans_like_an_enabled_w5500(void) {
    for (int m = 0; m < 3; m++) {
        for (int valid = 0; valid < 2; valid++) {
            for (int ssid = 0; ssid < 2; ssid++) {
                for (int manual = 0; manual < 2; manual++) {
                    const NetBootPlan p = planNetwork(both(MODES[m], valid, ssid && valid, manual));
                    const NetBootPlan w = planNetwork(s3m(MODES[m], valid, ssid && valid, manual));
                    TEST_ASSERT_TRUE(samePlan(p, w));
                }
            }
        }
    }
}

// The P4-NANO out of the box: Ethernet mode, the default configuration, the access point only
// as the fallback of a port that does not start
void test_builtin_port_ethernet_mode_without_config(void) {
    const NetBootPlan p = planNetwork(both(NetworkMode::ETHERNET, false, false, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.default_config);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.fallback_on_no_link);
    TEST_ASSERT_FALSE(p.auto_switch);
    TEST_ASSERT_FALSE(p.recovery_window);
    TEST_ASSERT_TRUE(needsFallback(p, EthProbeOutcome::NO_CHIP));
    TEST_ASSERT_FALSE(needsFallback(p, EthProbeOutcome::NO_LINK));
}

void test_builtin_port_auto_with_wifi_switches(void) {
    const NetBootPlan p = planNetwork(both(NetworkMode::AUTO, true, true, false));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.fallback == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.auto_switch);
    TEST_ASSERT_TRUE(p.fallback_on_no_link);
}

void test_builtin_port_wifi_mode_uses_the_station(void) {
    const NetBootPlan p = planNetwork(both(NetworkMode::WIFI, true, true, false));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.fallback == BootLink::NONE);
    TEST_ASSERT_FALSE(p.auto_switch);
}

// PDR 0002 D5: a board with Wi-Fi keeps the access point recovery, not the recovery window
void test_builtin_port_double_reset_starts_the_ap(void) {
    for (int m = 0; m < 3; m++) {
        const NetBootPlan p = planNetwork(both(MODES[m], true, true, true));
        TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
        TEST_ASSERT_TRUE(p.captive_portal);
        TEST_ASSERT_TRUE(p.ap_idle_timeout);
        TEST_ASSERT_FALSE(p.recovery_window);
    }
}

// A coprocessor that did not answer at boot: the caller plans the board without Wi-Fi, which
// is exactly the P4-ETH (Ethernet, recovery window after the double reset), in every mode
void test_coprocessor_not_answering_plans_a_board_without_wifi(void) {
    for (int m = 0; m < 3; m++) {
        for (int valid = 0; valid < 2; valid++) {
            for (int manual = 0; manual < 2; manual++) {
                const NetBootInput in = { false, true, false, (bool)valid, (bool)valid, (bool)manual, MODES[m] };
                const NetBootPlan p = planNetwork(in);
                TEST_ASSERT_TRUE(samePlan(p, planNetwork(ETHERNET_ONLY, valid, manual)));
                TEST_ASSERT_EQUAL((bool)manual, p.recovery_window);
                TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
            }
        }
    }
}

// The static IP (US-162, US-163) on a board with its own Ethernet port and Wi-Fi: the same
// session configuration as with the W5500, in every mode, configuration and double reset
void test_builtin_port_static_ip_like_an_enabled_w5500(void) {
    for (int m = 0; m < 3; m++) {
        for (int valid = 0; valid < 2; valid++) {
            for (int ssid = 0; ssid < 2; ssid++) {
                for (int manual = 0; manual < 2; manual++) {
                    const NetBootPlan p = planNetwork(withStaticIp(both(MODES[m], valid, ssid && valid, manual)));
                    const NetBootPlan w = planNetwork(withStaticIp(s3m(MODES[m], valid, ssid && valid, manual)));
                    TEST_ASSERT_EQUAL(w.static_ip, p.static_ip);
                    TEST_ASSERT_EQUAL(fallbackPlan(w).static_ip, fallbackPlan(p).static_ip);
                }
            }
        }
    }
}

// The P4-NANO with a static IP: Ethernet uses it, and so does the station the automatic
// switch moves to; the access point of the double reset does not
void test_builtin_port_uses_the_static_ip_on_both_links(void) {
    NetBootPlan p = planNetwork(withStaticIp(both(NetworkMode::AUTO, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::ETHERNET);
    TEST_ASSERT_TRUE(p.static_ip);
    TEST_ASSERT_TRUE(fallbackPlan(p).link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(fallbackPlan(p).static_ip);
    p = planNetwork(withStaticIp(both(NetworkMode::WIFI, true, true, false)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_STATION);
    TEST_ASSERT_TRUE(p.static_ip);
    p = planNetwork(withStaticIp(both(NetworkMode::ETHERNET, true, true, true)));
    TEST_ASSERT_TRUE(p.link == BootLink::WIFI_ACCESS_POINT);
    TEST_ASSERT_FALSE(p.static_ip);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_station_uses_the_static_ip);
    RUN_TEST(test_double_reset_ignores_the_static_ip);
    RUN_TEST(test_invalid_config_ignores_the_static_ip);
    RUN_TEST(test_w5500_uses_the_static_ip_and_its_ap_fallback_does_not);
    RUN_TEST(test_w5500_ethernet_mode_uses_the_static_ip);
    RUN_TEST(test_fallback_plan_keeps_the_static_ip_only_towards_the_station);
    RUN_TEST(test_boards_without_wifi_use_the_static_ip_on_ethernet);
    RUN_TEST(test_double_reset_without_wifi_uses_dhcp);
    RUN_TEST(test_board_without_network_never_uses_the_static_ip);
    RUN_TEST(test_links_that_use_the_static_ip);
    RUN_TEST(test_without_static_ip_the_flag_stays_off);
    RUN_TEST(test_auto_with_wifi_configured_switches_while_running);
    RUN_TEST(test_auto_without_ssid_falls_back_to_ap_without_switching);
    RUN_TEST(test_ethernet_mode_stays_on_the_cable);
    RUN_TEST(test_wifi_mode_ignores_the_w5500);
    RUN_TEST(test_double_reset_starts_ap_in_every_mode);
    RUN_TEST(test_needs_fallback_for_every_mode_and_outcome);
    RUN_TEST(test_fallback_plan_keeps_auto_switch_only_towards_the_station);
    RUN_TEST(test_boards_without_wifi_ignore_the_mode);
    RUN_TEST(test_builtin_port_plans_like_an_enabled_w5500);
    RUN_TEST(test_builtin_port_ethernet_mode_without_config);
    RUN_TEST(test_builtin_port_auto_with_wifi_switches);
    RUN_TEST(test_builtin_port_wifi_mode_uses_the_station);
    RUN_TEST(test_builtin_port_double_reset_starts_the_ap);
    RUN_TEST(test_coprocessor_not_answering_plans_a_board_without_wifi);
    RUN_TEST(test_builtin_port_static_ip_like_an_enabled_w5500);
    RUN_TEST(test_builtin_port_uses_the_static_ip_on_both_links);
    RUN_TEST(test_w5500_with_valid_config_tries_ethernet_then_station);
    RUN_TEST(test_w5500_without_config_tries_ethernet_then_ap);
    RUN_TEST(test_w5500_double_reset_starts_ap);
    RUN_TEST(test_valid_config_without_ssid_and_without_w5500_starts_ap);
    RUN_TEST(test_without_w5500_the_plan_has_no_fallback);
    RUN_TEST(test_fallback_to_ap_has_captive_portal_and_no_timeout);
    RUN_TEST(test_fallback_to_station_has_no_portal);
    RUN_TEST(test_boards_without_wifi_ignore_the_w5500_input);
    RUN_TEST(test_wifi_valid_config_starts_station);
    RUN_TEST(test_wifi_double_reset_starts_ap_with_timeout);
    RUN_TEST(test_wifi_invalid_config_starts_ap_without_timeout);
    RUN_TEST(test_no_wifi_never_starts_ap);
    RUN_TEST(test_no_wifi_double_reset_asks_recovery_window);
    RUN_TEST(test_board_without_links);
    RUN_TEST(test_default_config_only_without_wifi);
    return UNITY_END();
}
