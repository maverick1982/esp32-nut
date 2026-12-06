#ifndef NETIF_STATIC_IP_H
#define NETIF_STATIC_IP_H

#include <Network.h>
#include "StaticIp.h"

// Static IP of the Network page on a network interface of the core (US-162, US-163): the
// Wi-Fi station (WiFi.STA) and Ethernet (ETH) share NetworkInterface::config(). Writes the
// "[NETWORK] Static IP ..." line and returns true; when netif_ready is false or the core
// refuses the values, writes an ERROR line, starts the DHCP client again and returns false,
// so the board stays reachable
bool applyStaticIp(NetworkInterface& netif, const StaticIpConfig& cfg, bool netif_ready = true);

#endif // NETIF_STATIC_IP_H
