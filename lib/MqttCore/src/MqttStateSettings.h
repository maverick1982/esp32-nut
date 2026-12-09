#ifndef MQTT_STATE_SETTINGS_H
#define MQTT_STATE_SETTINGS_H

#include <Arduino.h>

/**
 * @brief Settings of the UPS state of the MQTT tab (US-169). Pure logic, native tests.
 *
 * A use of the shared MQTT client, independent of the log lines (MqttRunRule.h): on/off
 * and the interval of the periodic publish of <base>/status and <base>/state. Defaults:
 * off, 30 s. Kept in the NVS namespace "mqtt" with the broker.
 */
struct MqttStateSettings {
    bool enabled;
    uint16_t interval_s;
};

static const uint16_t MQTT_STATE_INTERVAL_MIN = 10;
static const uint16_t MQTT_STATE_INTERVAL_MAX = 3600;
static const uint16_t MQTT_STATE_INTERVAL_DEFAULT = 30;

inline MqttStateSettings mqttStateDefaults() {
    MqttStateSettings s = { false, MQTT_STATE_INTERVAL_DEFAULT };
    return s;
}

inline bool validStateInterval(long seconds) {
    return seconds >= MQTT_STATE_INTERVAL_MIN && seconds <= MQTT_STATE_INTERVAL_MAX;
}

// An interval a corrupted NVS entry could hold goes back to the default. enabled is kept:
// without a broker the client simply does not start
inline MqttStateSettings sanitize(MqttStateSettings s) {
    if (!validStateInterval(s.interval_s)) s.interval_s = MQTT_STATE_INTERVAL_DEFAULT;
    return s;
}

// Notice line of a change, logged with AppLogger::logNotice() like the other MQTT settings
// (MqttSettingsChange.h). Empty when nothing changed
inline String mqttStateChangeLine(const MqttStateSettings& old_s, const MqttStateSettings& new_s, const String& who) {
    if (!old_s.enabled && new_s.enabled) {
        return String("[MQTT] UPS state publishing enabled by '") + who + "': every " + String(new_s.interval_s) + " s";
    }
    if (old_s.enabled && !new_s.enabled) return String("[MQTT] UPS state publishing disabled by '") + who + "'";
    if (old_s.interval_s != new_s.interval_s) {
        return String("[MQTT] UPS state interval changed by '") + who + "': " + String(old_s.interval_s) + " -> " +
               String(new_s.interval_s) + " s";
    }
    return String("");
}

#endif  // MQTT_STATE_SETTINGS_H
