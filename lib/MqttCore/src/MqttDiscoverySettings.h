#ifndef MQTT_DISCOVERY_SETTINGS_H
#define MQTT_DISCOVERY_SETTINGS_H

#include <Arduino.h>
#include "MqttSettings.h"

/**
 * @brief Settings of the Home Assistant discovery of the MQTT tab (US-170). Pure logic,
 * native tests.
 *
 * A use of the shared MQTT client built on the UPS state (US-169): it is active only while
 * "Publish UPS state" is on too, and switching either off removes the entities from Home
 * Assistant. Defaults: off, prefix "homeassistant" (the default of the Home Assistant MQTT
 * integration). Kept in the NVS namespace "mqtt" with the broker.
 */
struct MqttDiscoverySettings {
    bool enabled;
    String prefix;
};

static const char* const MQTT_DISCOVERY_DEFAULT_PREFIX = "homeassistant";

inline MqttDiscoverySettings mqttDiscoveryDefaults() {
    MqttDiscoverySettings s = { false, String(MQTT_DISCOVERY_DEFAULT_PREFIX) };
    return s;
}

// The prefix is the first level of the config topics: the rules of the base topic
inline bool validDiscoveryPrefix(const String& prefix) {
    return validBaseTopic(prefix);
}

// A prefix a corrupted NVS entry could hold goes back to the default
inline MqttDiscoverySettings sanitize(MqttDiscoverySettings s) {
    if (!validDiscoveryPrefix(s.prefix)) s.prefix = MQTT_DISCOVERY_DEFAULT_PREFIX;
    return s;
}

// Notice line of a change, logged with AppLogger::logNotice() like the other MQTT settings.
// Empty when nothing changed
inline String mqttDiscoveryChangeLine(const MqttDiscoverySettings& old_s, const MqttDiscoverySettings& new_s,
                                      const String& who) {
    if (!old_s.enabled && new_s.enabled) {
        return String("[MQTT] Home Assistant discovery enabled by '") + who + "': prefix " + new_s.prefix;
    }
    if (old_s.enabled && !new_s.enabled) return String("[MQTT] Home Assistant discovery disabled by '") + who + "'";
    if (old_s.prefix != new_s.prefix) {
        return String("[MQTT] Home Assistant discovery prefix changed by '") + who + "': " + old_s.prefix + " -> " +
               new_s.prefix;
    }
    return String("");
}

// Notice line of the removals given up from the Web UI (US-174)
inline String mqttDiscoveryAbandonLine(const String& who) {
    return String("[MQTT] Home Assistant entity removal given up by '") + who + "'";
}

#endif  // MQTT_DISCOVERY_SETTINGS_H
