#ifndef NET_DEVICE_ID_H
#define NET_DEVICE_ID_H

#include <Arduino.h>
#include <stdio.h>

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

#endif  // NET_DEVICE_ID_H
