#ifndef MQTT_TOPICS_H
#define MQTT_TOPICS_H

#include <Arduino.h>

/**
 * @brief Topics of the board (US-168): <base>/availability for the Last Will
 * ("online"/"offline", retained), <base>/log for the System Log lines and the UPS state
 * topics below (US-169). The default base
 * is esp32-nut/<device id>, the device_id of /api/system-status (DeviceId.h).
 */
inline String mqttDefaultBaseTopic(const String& device_id) {
    return String("esp32-nut/") + device_id;
}

inline String mqttLogTopic(const String& base) {
    return base + "/log";
}

inline String mqttAvailabilityTopic(const String& base) {
    return base + "/availability";
}

// UPS state (US-169): the NUT status string, the JSON of the variables, and whether the
// board has values to publish ("true"/"false"). All retained
inline String mqttStatusTopic(const String& base) {
    return base + "/status";
}

inline String mqttStateTopic(const String& base) {
    return base + "/state";
}

inline String mqttUpsConnectedTopic(const String& base) {
    return base + "/ups_connected";
}

#endif  // MQTT_TOPICS_H
