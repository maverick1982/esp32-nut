#ifndef NET_DEVICE_ID_H
#define NET_DEVICE_ID_H

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

/**
 * @brief Identifier of the board: chip model and the last three bytes of the MAC, in upper
 * case (e.g. "ESP32-S3-A1B2C3"). The first three bytes are the Espressif OUI, the same on
 * every board. It is the device_id of /api/system-status and the MQTT client id (US-168).
 * Pure logic, native tests.
 */
inline String formatDeviceId(const char* chip_model, const uint8_t mac[6]) {
    char id[40];
    snprintf(id, sizeof(id), "%s-%02X%02X%02X", chip_model ? chip_model : "", mac[3], mac[4], mac[5]);
    return String(id);
}

/**
 * @brief The MAC that names the board (US-168 rework): fixed, read from eFuse, never the one
 * of the active link, so the id is the same on Wi-Fi, in AP mode, on Ethernet and before any
 * link is up. As the default hostname (US-127): the station MAC on a board with Wi-Fi, the
 * Ethernet MAC on a board without; the other one when the expected one cannot be read, zeros
 * only when neither can.
 */
inline void deviceIdMac(bool has_wifi, bool sta_ok, const uint8_t sta[6], bool eth_ok, const uint8_t eth[6],
                        uint8_t out[6]) {
    const uint8_t* src = nullptr;
    if (has_wifi && sta_ok) {
        src = sta;
    } else if (eth_ok) {
        src = eth;
    } else if (sta_ok) {
        src = sta;
    }
    if (src) {
        memcpy(out, src, 6);
    } else {
        memset(out, 0, 6);
    }
}

#endif  // NET_DEVICE_ID_H
