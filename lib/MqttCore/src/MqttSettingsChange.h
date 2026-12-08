#ifndef MQTT_SETTINGS_CHANGE_H
#define MQTT_SETTINGS_CHANGE_H

#include <Arduino.h>
#include "MqttSettings.h"

/**
 * @brief Notice line of a change of the broker settings (US-168), logged with
 * AppLogger::logNotice() like the changes of the syslog settings (ADR 0012). Lists what
 * changed; the password and the username are never written, only that they changed.
 * Empty when nothing changed. Pure logic, native tests.
 */
inline String mqttBrokerChangeLine(const MqttSettings& old_s, const MqttSettings& new_s, const String& who) {
    String changes;
    auto add = [&changes](const String& item) {
        if (changes.length() > 0) changes += ", ";
        changes += item;
    };
    if (old_s.host != new_s.host) {
        add(String("host ") + (old_s.host.length() > 0 ? old_s.host : String("(none)")) + " -> " + new_s.host);
    }
    if (old_s.port != new_s.port) add(String("port ") + String(old_s.port) + " -> " + String(new_s.port));
    if (old_s.base_topic != new_s.base_topic) add(String("base topic ") + old_s.base_topic + " -> " + new_s.base_topic);
    if (old_s.username != new_s.username) add("username changed");
    if (old_s.password != new_s.password) add("password changed");
    if (changes.length() == 0) return String("");
    return String("[MQTT] Broker settings changed by '") + who + "': " + changes;
}

#endif  // MQTT_SETTINGS_CHANGE_H
