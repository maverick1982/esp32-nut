#ifndef ETH_LINK_H
#define ETH_LINK_H

#include <Arduino.h>
#include "INetLink.h"
#include "LinkWaitReminder.h"
#include "StaticIp.h"
#include "board/board.h"

// Ethernet adapter of the net module (ADR 0010, US-092): the only code that calls ETH.*
// RMII port with pins and PHY from the board profile, or a W5500 on SPI with the pins set
// by the user in the Network page (US-126). Address by DHCP, or the static IP of the
// Network page (US-163); the ESP-IDF driver and the DHCP client reconnect by themselves,
// the link only reports and logs the changes.
class EthLink : public INetLink {
public:
    // saved_hostname: the name chosen in the Network page, "" for the default (US-113).
    // static_ip: the address to use instead of DHCP, when enabled (US-163)
    EthLink(const EthConfig& cfg, const String& saved_hostname, const StaticIpConfig& static_ip);

    NetLinkKind kind() const override { return NetLinkKind::ETHERNET; }
    void begin() override;
    void end() override;
    void loop(uint32_t now) override;
    // Link up with an IPv4 address
    bool isConnected() const override;
    // "192.168.1.50 (100 Mbps)", "Connecting" (link up, no address yet) or "Disconnected"
    String statusText() const override;
    String localIP() const override;
    void macAddress(uint8_t mac[6]) const override;
    void linkInfo(NetLinkInfo& out) const override;
    String hostname() const override { return m_hostname; }
    // ETH.begin() succeeded: false when the PHY or the W5500 did not answer
    bool started() const { return m_started; }
    // Link up, with or without an address (startup probe, US-126)
    bool linkUp() const;
    // A real IPv4 address: ETH.hasIP() alone stays true after setActive(false), which posts
    // no IP-lost event
    bool hasIP() const;
    // Issue #64: the MAC the W5500 uses instead of the one derived from ESP_MAC_ETH. Set
    // before begin(); only for an SPI module, which has no MAC of its own
    void setMac(const uint8_t mac[6]);
    // Issue #64, US-163: address of the running link (EthAddressing). Inactive on a W5500
    // kept on standby: no address at all, neither DHCP nor static, so it never holds one
    // (with the station MAC) while the station is on. Active again when the board comes
    // back to Ethernet: the static IP, or the DHCP client. Inactive clears the address at once
    void setActive(bool active);
    // The link uses the static IP: false without one, or when the core refused it
    bool usesStaticIp() const { return m_static.enabled; }
    // "No Ethernet link for N s" while the cable is missing (issue #136), on by default.
    // Off when the automatic switch falls back to Wi-Fi (US-127): the switch comes after
    // the same 10 s and says why, the reminder before it would only read as a fault
    void setLinkReminder(bool on) { m_linkReminder = on; }

private:
    void beginW5500(const char* hostname);
    void releaseW5500();
    void applyMac();
    // Hostname and static IP of the netif, right after ETH.begin()
    void configureNetif(const char* hostname);
    // Static IP on the netif, which exists only after ETH.begin(); DHCP if the core refuses it
    void setStaticAddress();
    // DHCP client off and address 0.0.0.0: the standby W5500 holds no address (US-163)
    void clearAddress();

    EthConfig m_cfg;
    String m_savedHostname;
    StaticIpConfig m_static;
    String m_hostname;
    bool m_started;
    bool m_lastConnected;
    bool m_lastLinkUp;
    // "No Ethernet link" repeated while the cable is missing (issue #136)
    LinkWaitReminder m_linkWait;
    bool m_linkReminder;
    bool m_hasMac;
    uint8_t m_mac[6];
};

#endif // ETH_LINK_H
