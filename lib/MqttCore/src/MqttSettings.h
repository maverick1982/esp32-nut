#ifndef MQTT_SETTINGS_H
#define MQTT_SETTINGS_H

#include <Arduino.h>
#include "ServerHost.h"

/**
 * @brief Settings of the MQTT broker of the MQTT tab (US-168, issue #69). Pure logic,
 * native tests.
 *
 * The broker is shared by the uses that publish (the System Log today, the UPS state
 * later): there is no master switch, the client runs only while a use is on (MqttRunRule.h).
 * Plain MQTT over TCP only, without TLS (docs/plans/mqtt-support.md §5). Kept in NVS and
 * changed from the Web UI behind the login; a wrong value cannot lock the user out, at
 * worst nothing reaches the broker.
 */
struct MqttSettings {
    String host;  // IPv4 address or host name, empty = broker not configured
    uint16_t port;
    String username;  // empty = no authentication
    String password;  // never returned by the API nor logged
    String base_topic;
};

static const uint16_t MQTT_DEFAULT_PORT = 1883;
static const size_t MQTT_HOST_MAX = SERVER_HOST_MAX;
static const size_t MQTT_TOPIC_MAX = 64;
static const size_t MQTT_USER_MAX = 64;
static const size_t MQTT_PASSWORD_MAX = 64;
// Bytes of messages esp-mqtt may keep waiting to be sent: the heap stops growing there
static const size_t MQTT_OUTBOX_LIMIT = 5120;

inline MqttSettings mqttDefaults(const String& default_base) {
    MqttSettings s = { String(""), MQTT_DEFAULT_PORT, String(""), String(""), default_base };
    return s;
}

// The broker is set: the client can be started
inline bool mqttConfigured(const MqttSettings& s) {
    return validServerHost(s.host);
}

// 1-64 characters, no wildcard ('+', '#') and no control character: the topics of the
// board are <base>/availability and <base>/log
inline bool validBaseTopic(const String& topic) {
    if (topic.length() == 0 || topic.length() > MQTT_TOPIC_MAX) return false;
    for (size_t i = 0; i < topic.length(); i++) {
        unsigned char c = (unsigned char)topic[i];
        if (c < 0x20 || c == 0x7F || c == '+' || c == '#') return false;
    }
    return true;
}

enum class MqttSettingsError : uint8_t { None, Host, Port, BaseTopic, Username, Password };

inline MqttSettingsError validateMqttSettings(const MqttSettings& s) {
    if (!validServerHost(s.host)) return MqttSettingsError::Host;
    if (s.port == 0) return MqttSettingsError::Port;
    if (!validBaseTopic(s.base_topic)) return MqttSettingsError::BaseTopic;
    if (s.username.length() > MQTT_USER_MAX) return MqttSettingsError::Username;
    if (s.password.length() > MQTT_PASSWORD_MAX) return MqttSettingsError::Password;
    return MqttSettingsError::None;
}

// Message of the 400 of POST /api/mqtt
inline const char* mqttSettingsErrorText(MqttSettingsError e) {
    switch (e) {
    case MqttSettingsError::Host: return "Invalid host";
    case MqttSettingsError::Port: return "Invalid port";
    case MqttSettingsError::BaseTopic: return "Invalid base topic";
    case MqttSettingsError::Username: return "Username too long";
    case MqttSettingsError::Password: return "Password too long";
    default: return "";
    }
}

// Field of the 400, so the Web UI marks the right input
inline const char* mqttSettingsErrorField(MqttSettingsError e) {
    switch (e) {
    case MqttSettingsError::Host: return "host";
    case MqttSettingsError::Port: return "port";
    case MqttSettingsError::BaseTopic: return "base_topic";
    case MqttSettingsError::Username: return "username";
    case MqttSettingsError::Password: return "password";
    default: return "";
    }
}

// Values a corrupted NVS entry could hold go back to the defaults; an invalid host leaves
// the broker not configured
// Base topic to keep in NVS: "" (key removed) for the default, so it follows the device id
inline String storedBaseTopic(const String& base_topic, const String& default_base) {
    return base_topic == default_base ? String("") : base_topic;
}

inline MqttSettings sanitize(MqttSettings s, const String& default_base) {
    if (s.host.length() > 0 && !validServerHost(s.host)) s.host = "";
    if (s.port == 0) s.port = MQTT_DEFAULT_PORT;
    if (!validBaseTopic(s.base_topic)) s.base_topic = default_base;
    if (s.username.length() > MQTT_USER_MAX) s.username = "";
    if (s.password.length() > MQTT_PASSWORD_MAX) s.password = "";
    return s;
}

#endif  // MQTT_SETTINGS_H
