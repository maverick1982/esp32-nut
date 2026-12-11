#ifndef NETWORK_MANAGER_H
#define NETWORK_MANAGER_H

#include <Arduino.h>
#include "board/board.h"
#include "NetBootPlan.h"
#include "EthBootProbe.h"
#include "NetLinkSelector.h"
#include "NetAutoSwitch.h"
#include "StaticIp.h"

class WifiStaLink;
class WifiApLink;
class EthLink;

// Network service of the net module (ADR 0010): creates the link chosen by the boot plan
// from the board profile and keeps it as the only active link (US-090)
class AppNetworkManager {
public:
    AppNetworkManager();
    ~AppNetworkManager();

    // Starts the link of the plan; ssid/password are used by the station only.
    // saved_hostname: the name chosen in the Network page, "" for the default (US-113)
    void begin(const BoardConfig& board, const NetBootPlan& plan, const String& ssid, const String& password,
               const String& saved_hostname);

    // US-126: Ethernet configuration to use instead of board.eth (a W5500 wired by the user)
    void setEthernetConfig(const EthConfig& cfg);
    // US-126: starts the Ethernet link and waits for cable link and DHCP (EthBootProbe, at
    // most about 20 s, resetting the task watchdog). The link stays active whatever the
    // outcome: the caller decides with needsFallback() whether to leave it (leaveEthernet())
    // and fall back to Wi-Fi (US-127); begin() with the Ethernet plan keeps it as it is.
    // tick, if set, runs at every step of the wait with millis() (the double reset window
    // of main.cpp). board: the profile with the capabilities found at boot, as for begin()
    // (withRuntimeWifi(), ADR 0016)
    EthProbeOutcome probeEthernet(const BoardConfig& board, const String& saved_hostname,
                                  void (*tick)(uint32_t now) = nullptr);
    // Outcome of the last probeEthernet(), WAITING if it never ran
    EthProbeOutcome ethProbe() const { return m_ethProbe; }
    // US-127: leaves the Ethernet link after the probe. standby keeps the W5500 started
    // outside the selector (AUTO mode: the board watches the cable while on Wi-Fi);
    // otherwise the module is stopped and its SPI bus released, as in US-126
    void leaveEthernet(bool standby);
    // US-127: switch between Ethernet and the Wi-Fi station while running (AUTO mode,
    // NetAutoSwitch). Set before begin()
    void setAutoSwitch(bool on) { m_autoSwitch = on; }
    // US-162, US-163: static IP saved in the Network page and whether this session uses it
    // (NetBootPlan::static_ip of the first plan). Set before probeEthernet() and begin():
    // the station and Ethernet get it (linkUsesStaticIp), the access point never
    void setStaticIp(const StaticIpConfig& config, bool use) {
        m_staticIp = config;
        m_useStaticIp = use;
    }
    // The W5500 is started but not the active link (on Wi-Fi in AUTO mode)
    bool ethStandby() const { return m_ethStandby; }
    // Number of link switches while running: the NUT server closes its sessions when it
    // changes, so the clients reconnect to the new address
    uint32_t linkChanges() const { return m_linkChanges; }

    // Gestisce il monitoraggio e la riconnessione
    void loop();

    // Ritorna true se la connessione è attiva
    bool isConnected() const;
    bool isApMode() const;
    // Status bar text of the active link, "Disconnected" without one
    String statusText() const;
    // "wifi", "ethernet", or "none" without a link
    const char* typeName() const;
    String localIP() const;
    void macAddress(uint8_t mac[6]) const;
    // Status of the active link for the Network page; type "none" without a link (US-112)
    void linkInfo(NetLinkInfo& out) const;
    // Name in use on the active link (US-113). The access point has none: then the name
    // the station will use (same MAC). "" without a link
    String hostname() const;
    // esp32-nut-xxxxxx from the MAC of the active link, "" without a link
    String defaultHostname() const;
    // Stations connected to the configuration access point, 0 outside AP mode
    uint32_t apStationCount() const;

private:
    // Name given to the Ethernet link: on a board with Wi-Fi, without a saved name, the
    // default of the name MAC, so the board has the same name on both links (US-127)
    String ethHostnameSeed(bool has_wifi) const;
    // The Ethernet link, with the station MAC on a W5500 of a board with Wi-Fi (issue #64)
    // and the static IP when the session uses it (US-163). A board's own Ethernet port keeps
    // its MAC (ADR 0016)
    EthLink* newEthLink(const EthConfig& cfg, bool has_wifi) const;
    // The station, with the static IP when the session uses it (US-162) and the name of the
    // Ethernet MAC on a board with its own Ethernet port (ADR 0016)
    WifiStaLink* newStaLink() const;
    // The static IP for a link, or a disabled one (DHCP) when the link does not use it
    StaticIpConfig staticIpFor(BootLink link) const;
    // The MAC of the default name of every link: the station MAC (US-127), or the Ethernet MAC
    // on a board with its own Ethernet port, whose Wi-Fi is a coprocessor with a MAC of its
    // own (ADR 0016). False when it cannot be read
    bool nameMac(uint8_t mac[6]) const;
    void switchLink(AutoAction action);

    NetLinkSelector m_selector;
    WifiStaLink* m_sta;
    WifiApLink* m_ap;
    EthLink* m_eth;
    String m_savedHostname;
    String m_ssid;
    String m_password;
    EthConfig m_ethCfg;
    bool m_hasEthCfg;
    bool m_hasWifi;
    bool m_ownEthPort = false;  // the board has its own Ethernet port (ADR 0016)
    EthProbeOutcome m_ethProbe;
    NetAutoSwitch m_autoSwitcher;
    bool m_autoSwitch;
    bool m_ethStandby;
    uint32_t m_linkChanges;
    StaticIpConfig m_staticIp;
    bool m_useStaticIp;
};

#endif // NETWORK_MANAGER_H
