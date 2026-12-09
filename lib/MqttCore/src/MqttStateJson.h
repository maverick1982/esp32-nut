#ifndef MQTT_STATE_JSON_H
#define MQTT_STATE_JSON_H

#include <Arduino.h>
#include <stddef.h>
#include "MqttSettings.h"

/**
 * @brief Payload of <base>/state (US-169): a flat JSON object with the variables a NUT
 * client sees, in the order of LIST VAR, e.g. {"battery.charge":100,"ups.status":"OL"}.
 * Pure logic, native tests.
 *
 * A value is a JSON number only when GET TYPE gives it no STRING flag (number) and its text
 * follows the JSON number grammar: a NUMBER with text (an override, driver.flag.ignorelb)
 * stays a string. The internal ups.status.* keys are left out here too.
 */
struct MqttStateValue {
    String name;
    String value;
    bool number;
};

// Largest payload the board builds. Measured on the native fixtures (test_record_replay,
// 2026-12-08): 1119 bytes, 44 variables, Eaton Ellipse PRO 650 (issue #110); 2048 leaves
// room for the custom variables of the NUT Server page and for larger UPS units
static const size_t MQTT_STATE_JSON_MAX = 2048;

// Output buffer of esp-mqtt: a whole <base>/state message (fixed header, topic of at most
// MQTT_TOPIC_MAX + "/state", payload). Messages larger than the buffer would be split by
// esp-mqtt, which is not verified with esp_mqtt_client_enqueue()
static const size_t MQTT_OUT_BUFFER_SIZE = MQTT_STATE_JSON_MAX + 256;

// The outbox holds a state, a status, an ups_connected and some log lines at once
static_assert(MQTT_OUTBOX_LIMIT >= MQTT_OUT_BUFFER_SIZE + 2 * 128 + 1024, "MQTT outbox too small for the UPS state");

// The text is a JSON number: -?(0|[1-9][0-9]*)(.[0-9]+)?([eE][+-]?[0-9]+)?
bool mqttJsonNumber(const char* text);

// Length written (without the terminator), or 0 when the whole object does not fit in cap:
// never a truncated JSON. out holds an empty string then
size_t formatMqttStateJson(const MqttStateValue* vars, size_t n, char* out, size_t cap);

#endif  // MQTT_STATE_JSON_H
