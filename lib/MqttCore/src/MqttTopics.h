#ifndef MQTT_TOPICS_H
#define MQTT_TOPICS_H

#include <Arduino.h>

/**
 * @brief Topics of the board (US-168): <base>/availability for the Last Will
 * ("online"/"offline", retained) and <base>/log for the System Log lines. The default base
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

#endif  // MQTT_TOPICS_H
