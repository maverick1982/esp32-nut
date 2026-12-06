#include "network/netif_static_ip.h"
#include "core/app_logger.h"

static IPAddress toIPAddress(uint32_t addr) {
    return IPAddress((uint8_t)(addr >> 24), (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr);
}

// NetworkInterface::config() (WiFi.STA.config(), ETH.config()), never WiFi.config():
// WiFiSTA.cpp of the core takes a mask whose first octet is not 255 (a /7, 254.0.0.0) for the
// Arduino order ip, dns, gateway, subnet and swaps the parameters. config() stops the DHCP
// client, sets address and DNS (main and backup) and raises ESP_NETIF_HAS_STATIC_IP_BIT, so
// STAClass::connect() does not start DHCP again; WiFi.disconnect() of the reconnection keeps
// it, end() + begin() set it again
bool applyStaticIp(NetworkInterface& netif, const StaticIpConfig& cfg, bool netif_ready) {
    const bool ok = netif_ready && netif.config(toIPAddress(cfg.ip), toIPAddress(cfg.gateway), toIPAddress(cfg.mask),
                                                toIPAddress(cfg.dns1), toIPAddress(cfg.dns2));
    if (!ok) {
        AppLogger::log("ERROR", "[NETWORK] Could not set the static IP: using DHCP");
        // An address of 0 starts the DHCP client again, in case config() stopped it first
        netif.config(IPAddress(), IPAddress(), IPAddress());
        return false;
    }
    AppLogger::log("INFO", "[NETWORK] Static IP %s", StaticIp::describe(cfg).c_str());
    return true;
}
