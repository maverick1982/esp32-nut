#ifndef MQTT_DISCOVERY_TABLE_H
#define MQTT_DISCOVERY_TABLE_H

#include <Arduino.h>
#include "MqttStateJson.h"

/**
 * @brief Entities of the Home Assistant discovery (US-170). Pure logic, native tests.
 *
 * A fixed table: a sensor for each NUT variable of the table that the UPS exposes, read
 * from <base>/state, plus the status string and two binary sensors read from <base>/status.
 * A new sensor is a new row (ADR 0010), no special code.
 */
struct MqttDiscoveryEntity {
    const char* component;     // "sensor" or "binary_sensor"
    const char* object_id;     // last level of the config topic, part of unique_id
    const char* name;          // entity name; Home Assistant shows it after the device name
    const char* var;           // NUT variable in <base>/state; nullptr: read from <base>/status
    const char* status_flag;   // binary sensor: the word of the status string that means on
    const char* unit;          // nullptr: none
    const char* device_class;  // nullptr: none
    const char* state_class;   // nullptr: none
};

static const uint8_t MQTT_DISCOVERY_ENTITIES = 11;

const MqttDiscoveryEntity& mqttDiscoveryEntity(uint8_t index);

// One bit per entity to publish: the sensors of the variables in values, and always the
// status and the binary sensors
uint16_t mqttDiscoveryMask(const MqttStateValue* values, size_t n);

// Who the board is, from the network and the firmware
struct MqttDiscoveryIdentity {
    String device_id;  // identifier of the device and node_id of the topics
    String name;       // host name of the Network page (US-113)
    String url;        // configuration_url, the Web UI
    String sw;         // firmware version
};

struct MqttDiscoveryDevice {
    MqttDiscoveryIdentity id;
    String mfr;    // empty: not published
    String model;  // empty: not published

    bool sameAs(const MqttDiscoveryDevice& o) const {
        return id.device_id == o.id.device_id && id.name == o.id.name && id.url == o.id.url && id.sw == o.id.sw &&
               mfr == o.mfr && model == o.model;
    }
};

// Manufacturer and model from device.mfr/device.model, else ups.mfr/ups.model
MqttDiscoveryDevice mqttDiscoveryDevice(const MqttDiscoveryIdentity& identity, const MqttStateValue* values, size_t n);

// <prefix>/<component>/<node_id>/<object_id>/config
String mqttDiscoveryTopic(const String& prefix, uint8_t entity, const String& node_id);

#endif  // MQTT_DISCOVERY_TABLE_H
