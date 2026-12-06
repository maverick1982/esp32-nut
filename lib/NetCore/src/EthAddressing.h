#ifndef ETH_ADDRESSING_H
#define ETH_ADDRESSING_H

#include <stdint.h>

/**
 * @brief Which IPv4 address the Ethernet netif holds (US-163, issue #64).
 *
 * Pure logic, so it runs in the native unit tests. A W5500 kept on standby while the board
 * is on Wi-Fi (AUTO mode, US-127) has the station MAC: it holds no address at all, neither
 * the static one nor one from DHCP, so the same address (and the same MAC) is never on two
 * interfaces together. The active link takes the static IP of the Network page when the
 * session uses it, otherwise asks DHCP.
 */
enum class EthAddressing : uint8_t { NONE, DHCP, STATIC };

inline EthAddressing ethAddressing(bool active, bool static_ip) {
    if (!active) return EthAddressing::NONE;
    return static_ip ? EthAddressing::STATIC : EthAddressing::DHCP;
}

#endif // ETH_ADDRESSING_H
