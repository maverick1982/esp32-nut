#ifndef TIME_SETTINGS_H
#define TIME_SETTINGS_H

#include <Arduino.h>
#include "TimeZones.h"
#include "ServerHost.h"

/**
 * @brief Network time settings of Board Settings (US-117). Pure logic, native tests.
 *
 * Kept in NVS and changed from the Web UI (behind the login). The time is only shown and
 * written in the logs (ADR 0009): a wrong value cannot lock anyone out, so these are user
 * settings with safe defaults (NTP on, pool.ntp.org, UTC).
 */
struct TimeSettings {
    bool ntp;
    String server;  // IPv4 address or host name
    String zone;    // IANA name of TimeZones.h
    // NTP server of DHCP option 42 first, server above as the fallback (US-145)
    bool dhcp;
};

static const size_t NTP_SERVER_MAX = SERVER_HOST_MAX;
static const char* const NTP_DEFAULT_SERVER = "pool.ntp.org";

inline TimeSettings timeDefaults() {
    TimeSettings s = { true, String(NTP_DEFAULT_SERVER), String(TIME_ZONE_DEFAULT), false };
    return s;
}

// A host name (letters, digits, '-', '.') or an IPv4 address, 1-63 characters (ServerHost.h)
inline bool validNtpServer(const String& host) {
    return validServerHost(host);
}

// Values a corrupted NVS entry could hold: an unknown zone goes back to UTC, an invalid
// server is dropped, and NTP without a server would only fail, so it is turned off. dhcp
// keeps its value: without NTP it has no effect
inline TimeSettings sanitize(TimeSettings s) {
    if (!findTimeZone(s.zone.c_str())) s.zone = TIME_ZONE_DEFAULT;
    if (s.server.length() > 0 && !validNtpServer(s.server)) s.server = "";
    if (s.server.length() == 0) s.ntp = false;
    return s;
}

#endif // TIME_SETTINGS_H
