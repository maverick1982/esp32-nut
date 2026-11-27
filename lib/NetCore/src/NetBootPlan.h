#ifndef NET_BOOT_PLAN_H
#define NET_BOOT_PLAN_H

#include <stdint.h>
#include "EthBootProbe.h"
#include "board/board.h"

/**
 * @brief Which network link the board starts with (ADR 0010 §3, PDR 0001 D7, PDR 0002 D5).
 *
 * Pure logic, so it runs in the native unit tests for boards with and without Wi-Fi.
 *
 * - With Wi-Fi: the access point (with the captive portal) when the configuration is
 *   missing or invalid, or after the double reset; otherwise the station. The AP idle
 *   timeout runs only after the double reset with a valid configuration: there is a
 *   normal mode to go back to.
 * - Without Wi-Fi there is no access point: Ethernet when the board has it. The double
 *   reset asks for the recovery window of the web credentials instead (US-091). A missing
 *   or invalid configuration has no setup page to fill in either: the board saves the
 *   default NUT settings and joins the network with DHCP (US-092).
 * - With Wi-Fi and a W5500 enabled by the user (US-126): Ethernet first, with Wi-Fi as
 *   the fallback (the station when it is configured, otherwise the access point) if the
 *   module does not answer or gets no address (EthBootProbe). Only one link at a time
 *   (PDR 0002 D3). The double reset still starts the access point.
 * - With Wi-Fi and an Ethernet port of its own (ADR 0015, a P4 board with a Wi-Fi
 *   coprocessor): the same plan as with the W5500, the port taking its place. Without a
 *   coprocessor that answered at boot, the board has no Wi-Fi and gets the plan of a board
 *   without it (has_wifi false, decided by the caller).
 * - The link mode chosen in the Network page (US-127) refines the W5500 case:
 *   - WIFI: the W5500 is not used, the plan is the one of a board without it;
 *   - AUTO: as above; a cable without link or address also falls back to Wi-Fi, and with
 *     the station as the fallback the board then switches between the two while running
 *     (`auto_switch`, NetAutoSwitch). Never to or from the access point;
 *   - ETHERNET: cable only. Only a module that does not answer (NO_CHIP) falls back to
 *     Wi-Fi, so a wrong pin cannot lock the user out; without a cable the board stays on
 *     Ethernet with no network (double reset for the access point).
 * - A saved static IP is one configuration for the station (US-162) and Ethernet (US-163):
 *   the link the board starts with uses it, and so does the link the automatic switch
 *   moves to. Never the access point. The double reset ignores it (access point with
 *   Wi-Fi, recovery window with DHCP without Wi-Fi) without erasing it, so the next
 *   normal boot uses it again.
 */
struct BoardCaps {
    bool has_wifi;
    bool has_ethernet;
};

enum class BootLink : uint8_t { WIFI_STATION, WIFI_ACCESS_POINT, ETHERNET, NONE };

struct NetBootPlan {
    BootLink link;
    bool captive_portal;
    bool ap_idle_timeout;
    bool recovery_window;
    // Save the default configuration before starting (boards without Wi-Fi, US-092; a
    // W5500 board that ends up on Ethernet without a configuration, US-126)
    bool default_config;
    // Link to start if `link` (the W5500) does not come up, NONE = no fallback (US-126)
    BootLink fallback;
    // Switch between Ethernet and the Wi-Fi station while running (AUTO mode, US-127)
    bool auto_switch;
    // A cable without link or address also uses the fallback, not only a silent module (US-127)
    bool fallback_on_no_link;
    // The session uses the saved static IP instead of DHCP on the station and on Ethernet,
    // the first link and the one the automatic switch moves to (US-162, US-163)
    bool static_ip;
};

struct NetBootInput {
    bool has_wifi;
    bool has_ethernet;
    bool spi_eth;        // W5500 enabled by the user (US-126); next to has_ethernet on Wi-Fi boards
    bool config_valid;
    bool wifi_ssid_set;  // the saved configuration names a Wi-Fi network
    bool manual_trigger; // double reset
    NetworkMode mode;    // link chosen in the Network page, meaningful with Wi-Fi and Ethernet (US-127)
    bool static_ip = false; // a valid static IP is saved and turned on (US-162)
};

// Whether a link uses the static IP of the session: the station and Ethernet do, the
// access point never (US-163)
inline bool linkUsesStaticIp(bool session_static_ip, BootLink link) {
    return session_static_ip && (link == BootLink::WIFI_STATION || link == BootLink::ETHERNET);
}

inline NetBootPlan planNetwork(const NetBootInput& in) {
    NetBootPlan plan = { BootLink::NONE, false, false, false, false, BootLink::NONE, false, false, false };
    if (in.has_wifi) {
        // The W5500 (US-126) or the board's own port (ADR 0015): one rule for both
        const bool use_eth = (in.spi_eth || in.has_ethernet) && in.mode != NetworkMode::WIFI;
        if (use_eth && !in.manual_trigger) {
            plan.link = BootLink::ETHERNET;
            plan.fallback = (in.config_valid && in.wifi_ssid_set) ? BootLink::WIFI_STATION
                                                                  : BootLink::WIFI_ACCESS_POINT;
            plan.default_config = !in.config_valid;
            if (in.mode == NetworkMode::AUTO) {
                plan.fallback_on_no_link = true;
                plan.auto_switch = plan.fallback == BootLink::WIFI_STATION;
            }
        } else if (!in.config_valid || in.manual_trigger) {
            plan.link = BootLink::WIFI_ACCESS_POINT;
            plan.captive_portal = true;
            plan.ap_idle_timeout = in.manual_trigger && in.config_valid;
        } else if (!in.wifi_ssid_set) {
            // A valid configuration without a network name (saved for Ethernet): no station
            // to join, so the access point asks for it, with nothing to go back to
            plan.link = BootLink::WIFI_ACCESS_POINT;
            plan.captive_portal = true;
        } else {
            plan.link = BootLink::WIFI_STATION;
        }
        plan.static_ip = linkUsesStaticIp(in.static_ip && !in.manual_trigger, plan.link);
        return plan;
    }
    if (in.has_ethernet) plan.link = BootLink::ETHERNET;
    plan.recovery_window = in.manual_trigger;
    plan.default_config = !in.config_valid;
    plan.static_ip = linkUsesStaticIp(in.static_ip && !in.manual_trigger, plan.link);
    return plan;
}

inline NetBootPlan planNetwork(BoardCaps caps, bool config_valid, bool manual_trigger) {
    const NetBootInput in = { caps.has_wifi, caps.has_ethernet, false, config_valid, config_valid, manual_trigger,
                              NetworkMode::AUTO };
    return planNetwork(in);
}

// Whether the outcome of the startup probe of the W5500 sends the board to the fallback
// link: a module that does not answer always does (when there is a fallback), a cable
// without link or address only in AUTO mode (US-127)
inline bool needsFallback(const NetBootPlan& p, EthProbeOutcome o) {
    switch (o) {
        case EthProbeOutcome::NO_CHIP: return p.fallback != BootLink::NONE;
        case EthProbeOutcome::NO_LINK:
        case EthProbeOutcome::NO_IP: return p.fallback != BootLink::NONE && p.fallback_on_no_link;
        default: return false;
    }
}

// The plan to follow when the first link did not come up: the access point of a fallback
// has the captive portal and no idle timeout (there is no working link to go back to).
// Only the station keeps the automatic switch back to Ethernet (US-127)
inline NetBootPlan fallbackPlan(const NetBootPlan& plan) {
    NetBootPlan next = plan;
    next.link = plan.fallback;
    next.fallback = BootLink::NONE;
    next.default_config = false;
    next.captive_portal = plan.fallback == BootLink::WIFI_ACCESS_POINT;
    next.ap_idle_timeout = false;
    next.auto_switch = plan.auto_switch && next.link == BootLink::WIFI_STATION;
    next.fallback_on_no_link = false;
    next.static_ip = plan.static_ip && next.link == BootLink::WIFI_STATION;
    return next;
}

#endif // NET_BOOT_PLAN_H
