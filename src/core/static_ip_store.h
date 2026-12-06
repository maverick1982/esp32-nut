#ifndef CORE_STATIC_IP_STORE_H
#define CORE_STATIC_IP_STORE_H

#include "StaticIp.h"

/**
 * Static IP of the Network page (US-162), in the NVS namespace "net" of the hostname,
 * keys "sip_on" (bool) and "sip_ip", "sip_mask", "sip_gw", "sip_dns1", "sip_dns2"
 * (addresses in the host order of StaticIpConfig). Not in the config_json of
 * ConfigManager, like the hostname: saving it from the first-setup access point must not
 * create a Wi-Fi configuration. No key means DHCP.
 */
class StaticIpStore {
public:
    // The saved configuration. A static IP that is on but breaks a rule of
    // StaticIp::validate comes back off (WARN), with its addresses, so the board uses DHCP
    StaticIpConfig load();
    // false when a write fails
    bool save(const StaticIpConfig& config);
};

#endif // CORE_STATIC_IP_STORE_H
