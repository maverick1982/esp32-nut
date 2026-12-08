#ifndef NET_SERVER_HOST_H
#define NET_SERVER_HOST_H

#include <Arduino.h>

/**
 * @brief Address of a server the board connects to (syslog, NTP, MQTT broker): a host name
 * (letters, digits, '-', '.') or an IPv4 address, 1-63 characters, not starting with '.' or
 * '-' and not ending with '.'. Pure logic, native tests.
 */
static const size_t SERVER_HOST_MAX = 63;

inline bool validServerHost(const String& host) {
    if (host.length() == 0 || host.length() > SERVER_HOST_MAX) return false;
    for (size_t i = 0; i < host.length(); i++) {
        char c = host[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
        if (!ok) return false;
    }
    return host[0] != '.' && host[0] != '-' && host[host.length() - 1] != '.';
}

#endif  // NET_SERVER_HOST_H
