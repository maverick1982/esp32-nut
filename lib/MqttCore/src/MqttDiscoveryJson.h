#ifndef MQTT_DISCOVERY_JSON_H
#define MQTT_DISCOVERY_JSON_H

#include <Arduino.h>
#include "MqttDiscoveryTable.h"
#include "MqttStateJson.h"

/**
 * @brief Config payload of a Home Assistant discovery entity (US-170). Pure logic, native
 * tests.
 *
 * Full key names (not the abbreviations) for whoever reads them on the broker. Each entity
 * is available only while <base>/availability is "online" and <base>/ups_connected is
 * "true" (availability_mode all), so it turns unavailable with the board offline or the UPS
 * missing. No object_id nor default_entity_id: Home Assistant builds the entity_id from the
 * device name and the entity name (MQTT integration documentation, 2026.12).
 */

// Measured with a host name of 63 characters, a base topic of 64 and manufacturer and model
// of 63 (test_longest_fields_fit): 1029 bytes for the longest entity; the rest is room for
// escapes in the names that come from the user and the UPS
static const size_t MQTT_DISCOVERY_JSON_MAX = 1280;
// Topic (prefix of 64, component, node, object) and header: one message in the out buffer
static_assert(MQTT_DISCOVERY_JSON_MAX + 160 <= MQTT_OUT_BUFFER_SIZE, "a config fits the esp-mqtt out buffer");

// The config of entity into out; 0 and an empty out when it does not fit in cap, never a
// truncated payload
size_t formatDiscoveryConfig(const MqttDiscoveryDevice& device, const String& base, uint8_t entity, char* out,
                             size_t cap);

#endif  // MQTT_DISCOVERY_JSON_H
