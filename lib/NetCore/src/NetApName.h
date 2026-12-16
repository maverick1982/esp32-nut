#ifndef NET_AP_NAME_H
#define NET_AP_NAME_H

#include <Arduino.h>
#include <stdio.h>

/**
 * @brief Name of the access point of the boards with Wi-Fi (US-173): the prefix of the board
 * profile and the last three bytes of the station MAC in upper case, e.g. "ESP32-NUT-D2F3B4".
 * The same digits as the default hostname (esp32-nut-d2f3b4, NetHostname.h) and the device id
 * (DeviceId.h), so two boards in access point mode at the same time have different names.
 * Pure logic, native tests.
 */
namespace NetApName {

constexpr const char* kPrefix = "ESP32-NUT";

// Empty without a prefix: a board without Wi-Fi has no access point
inline String forMac(const char* prefix, const uint8_t mac[6]) {
    if (!prefix || !prefix[0]) return String();
    char name[40];
    snprintf(name, sizeof(name), "%s-%02X%02X%02X", prefix, mac[3], mac[4], mac[5]);
    return String(name);
}

} // namespace NetApName

#endif // NET_AP_NAME_H
