#ifndef STATIC_IP_H
#define STATIC_IP_H

#include <Arduino.h>
#include <stdint.h>
#include <stdio.h>

/**
 * @brief Static IPv4 address of the Network page (US-162, issue #170).
 *
 * Pure logic, so it runs in the native unit tests; the Web UI repeats the same rules and
 * messages. The addresses are in host order, first octet in the high byte
 * (a << 24 | b << 16 | c << 8 | d), so the subnet arithmetic reads naturally. This is not
 * the lwIP order of formatIpv4() in TimeCore (first octet in the low byte), hence the
 * formatter of its own. 0 means "not set"; for dns2 it means "no secondary DNS".
 *
 * Rules of the spec: IP, gateway and DNS are unicast host addresses (not 0.x.x.x, not
 * 127.x.x.x, not 224.0.0.0 and above); the mask is contiguous, /1 to /30 (a /31 or /32
 * has no host address besides the board); the IP is in the subnet of the gateway and is
 * neither its network address, its broadcast nor the gateway itself.
 */
struct StaticIpConfig {
    bool enabled = false;
    uint32_t ip = 0;
    uint32_t mask = 0;
    uint32_t gateway = 0;
    uint32_t dns1 = 0;
    uint32_t dns2 = 0;

    bool operator==(const StaticIpConfig& o) const {
        return enabled == o.enabled && ip == o.ip && mask == o.mask && gateway == o.gateway && dns1 == o.dns1 &&
               dns2 == o.dns2;
    }
    bool operator!=(const StaticIpConfig& o) const { return !(*this == o); }
};

namespace StaticIp {

enum class Field : uint8_t { NONE, IP, MASK, GATEWAY, DNS1, DNS2 };

enum class Error : uint8_t {
    NONE,
    INVALID_IP,
    INVALID_MASK,
    INVALID_GATEWAY,
    OUTSIDE_SUBNET,
    NETWORK_ADDRESS,
    BROADCAST_ADDRESS,
    SAME_AS_GATEWAY,
    INVALID_DNS1,
    INVALID_DNS2
};

// Only "a.b.c.d": four decimal octets 0-255, no spaces, signs or leading zeros ("0" is
// fine, "01" is not: some parsers read it as octal)
inline bool parse(const char* s, uint32_t& out) {
    if (!s) return false;
    uint32_t addr = 0;
    for (int octet = 0; octet < 4; octet++) {
        if (octet > 0) {
            if (*s != '.') return false;
            s++;
        }
        if (*s < '0' || *s > '9') return false;
        if (*s == '0' && s[1] >= '0' && s[1] <= '9') return false;
        uint32_t value = 0;
        int digits = 0;
        while (*s >= '0' && *s <= '9') {
            if (++digits > 3) return false;
            value = value * 10 + (uint32_t)(*s - '0');
            s++;
        }
        if (value > 255) return false;
        addr = (addr << 8) | value;
    }
    if (*s != '\0') return false;
    out = addr;
    return true;
}

// "" for 0 (not set), otherwise "a.b.c.d"
inline String format(uint32_t addr) {
    if (addr == 0) return String();
    char text[16];
    snprintf(text, sizeof(text), "%u.%u.%u.%u", (unsigned)(addr >> 24), (unsigned)((addr >> 16) & 0xFF),
             (unsigned)((addr >> 8) & 0xFF), (unsigned)(addr & 0xFF));
    return String(text);
}

// Prefix length of a contiguous mask, -1 when the ones are not contiguous
inline int prefixLength(uint32_t mask) {
    int prefix = 0;
    while (prefix < 32 && (mask & (0x80000000u >> prefix))) prefix++;
    const uint32_t expected = prefix == 0 ? 0 : 0xFFFFFFFFu << (32 - prefix);
    return mask == expected ? prefix : -1;
}

inline const char* fieldName(Field f) {
    switch (f) {
        case Field::IP: return "ip";
        case Field::MASK: return "mask";
        case Field::GATEWAY: return "gateway";
        case Field::DNS1: return "dns1";
        case Field::DNS2: return "dns2";
        default: return "";
    }
}

inline const char* errorMessage(Error e) {
    switch (e) {
        case Error::INVALID_IP: return "Invalid IP address";
        case Error::INVALID_MASK:
            return "Invalid subnet mask: use a contiguous mask from /1 (128.0.0.0) to /30 (255.255.255.252)";
        case Error::INVALID_GATEWAY: return "Invalid gateway";
        case Error::OUTSIDE_SUBNET: return "The IP address must be in the same subnet as the gateway";
        case Error::NETWORK_ADDRESS: return "The IP address cannot be the network address";
        case Error::BROADCAST_ADDRESS: return "The IP address cannot be the broadcast address";
        case Error::SAME_AS_GATEWAY: return "The IP address cannot be the same as the gateway";
        case Error::INVALID_DNS1: return "Invalid primary DNS server";
        case Error::INVALID_DNS2: return "Invalid secondary DNS server";
        default: return "";
    }
}

// Not 0.x.x.x, not loopback, not multicast, reserved or broadcast
inline bool isUnicastHost(uint32_t addr) {
    const uint32_t first = addr >> 24;
    return first != 0 && first != 127 && first < 224;
}

// "192.168.1.50/24, gateway 192.168.1.254, DNS 1.1.1.1, 8.8.8.8" (no secondary DNS when
// dns2 is 0): the text of the "[NETWORK] Static IP" line, the same on Wi-Fi and Ethernet
inline String describe(const StaticIpConfig& c) {
    String text = format(c.ip) + "/" + String(prefixLength(c.mask)) + ", gateway " + format(c.gateway) + ", DNS " +
                  format(c.dns1);
    if (c.dns2 != 0) text += ", " + format(c.dns2);
    return text;
}

// The first rule that fails, with its field; always NONE when the static IP is off
inline Error validate(const StaticIpConfig& c, Field& field) {
    field = Field::NONE;
    if (!c.enabled) return Error::NONE;
    Error error = Error::NONE;
    const int prefix = prefixLength(c.mask);
    if (!isUnicastHost(c.ip)) {
        error = Error::INVALID_IP;
        field = Field::IP;
    } else if (prefix < 1 || prefix > 30) {
        error = Error::INVALID_MASK;
        field = Field::MASK;
    } else if (!isUnicastHost(c.gateway)) {
        error = Error::INVALID_GATEWAY;
        field = Field::GATEWAY;
    } else if ((c.ip & c.mask) != (c.gateway & c.mask)) {
        error = Error::OUTSIDE_SUBNET;
        field = Field::IP;
    } else if ((c.ip & ~c.mask) == 0) {
        error = Error::NETWORK_ADDRESS;
        field = Field::IP;
    } else if ((c.ip | c.mask) == 0xFFFFFFFFu) {
        error = Error::BROADCAST_ADDRESS;
        field = Field::IP;
    } else if (c.ip == c.gateway) {
        error = Error::SAME_AS_GATEWAY;
        field = Field::IP;
    } else if ((c.gateway & ~c.mask) == 0 || (c.gateway | c.mask) == 0xFFFFFFFFu) {
        error = Error::INVALID_GATEWAY;
        field = Field::GATEWAY;
    } else if (!isUnicastHost(c.dns1)) {
        error = Error::INVALID_DNS1;
        field = Field::DNS1;
    } else if (c.dns2 != 0 && !isUnicastHost(c.dns2)) {
        error = Error::INVALID_DNS2;
        field = Field::DNS2;
    }
    return error;
}

} // namespace StaticIp

#endif // STATIC_IP_H
