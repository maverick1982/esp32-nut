#ifndef MQTT_STATUS_H
#define MQTT_STATUS_H

#include <Arduino.h>
#include "MqttRunRule.h"  // MqttUse

/**
 * @brief State of the MQTT connection for the Web UI (US-168). Pure logic, native tests.
 *
 * Idle: no client, with the reason: no use on ("Idle: nothing to publish"), broker not set,
 * or no station/Ethernet link (AP mode, "Idle: not connected"). Connecting: the client is
 * trying. Connected: the broker accepted the session. Error: the last attempt failed, the
 * client tries again (detail in `error`).
 */
enum class MqttState : uint8_t { Idle, Connecting, Connected, Error };

enum class MqttIdleReason : uint8_t { None, NothingToPublish, NotConfigured, NotConnected };

inline const char* mqttStateName(MqttState s) {
    switch (s) {
    case MqttState::Connecting: return "connecting";
    case MqttState::Connected: return "connected";
    case MqttState::Error: return "error";
    default: return "idle";
    }
}

inline const char* mqttIdleReasonName(MqttIdleReason r) {
    switch (r) {
    case MqttIdleReason::NothingToPublish: return "nothing_to_publish";
    case MqttIdleReason::NotConfigured: return "not_configured";
    case MqttIdleReason::NotConnected: return "not_connected";
    default: return "";
    }
}

// Why the client does not run; None when it should run
inline MqttIdleReason mqttIdleReason(bool configured, uint8_t uses, bool network_up) {
    if (uses == 0) return MqttIdleReason::NothingToPublish;
    if (!configured) return MqttIdleReason::NotConfigured;
    if (!network_up) return MqttIdleReason::NotConnected;
    return MqttIdleReason::None;
}

struct MqttStatus {
    MqttState state;
    MqttIdleReason idle_reason;  // only with state Idle
    String broker;               // "host:port", empty when not configured
    String client_id;            // the device_id
    uint32_t published;          // messages handed to esp-mqtt
    uint32_t failed;             // messages esp-mqtt refused (outbox full, client error)
    String error;                // last connection problem, empty when none
    uint8_t uses;                // MqttUse bits switched on
    uint32_t state_published_ms; // millis() of the last <base>/state handed to esp-mqtt, 0 = never (US-169)
    uint8_t ha_entities;         // Home Assistant entities published under the current prefix (US-170)
    bool ha_cleanup_pending;     // a removal of Home Assistant entities is queued (US-174)
};

#endif  // MQTT_STATUS_H
