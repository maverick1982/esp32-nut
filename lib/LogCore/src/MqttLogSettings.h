#ifndef MQTT_LOG_SETTINGS_H
#define MQTT_LOG_SETTINGS_H

#include <stdint.h>
#include "LogLevel.h"
#include "LogOutputFilter.h"

/**
 * @brief Settings of the MQTT output of Remote logging (US-168). Pure logic, native tests.
 *
 * Only what the log lines need: on/off, minimum level and rate limit. The broker is in the
 * MQTT tab (MqttSettings.h); these settings stay in the NVS namespace "logout" with the
 * syslog ones (ADR 0012). Defaults: off, INFO, 10 lines/s.
 */
struct MqttLogSettings {
    bool enabled;
    LogLevel min_level;
    uint16_t rate;  // lines per second, see LogOutputFilter
};

inline MqttLogSettings mqttLogDefaults() {
    MqttLogSettings s = { false, LogLevel::INFO, LogOutputFilter::DEFAULT_RATE };
    return s;
}

// Values a corrupted NVS entry could hold go back to the defaults. enabled is kept: without
// a broker the client simply does not start
inline MqttLogSettings sanitize(MqttLogSettings s) {
    const MqttLogSettings d = mqttLogDefaults();
    if ((uint8_t)s.min_level >= LOG_LEVEL_COUNT) s.min_level = d.min_level;
    if (s.rate < LogOutputFilter::MIN_RATE || s.rate > LogOutputFilter::MAX_RATE) s.rate = d.rate;
    return s;
}

#endif  // MQTT_LOG_SETTINGS_H
