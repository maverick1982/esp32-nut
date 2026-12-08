#ifndef MQTT_LOG_CHANGE_H
#define MQTT_LOG_CHANGE_H

#include <Arduino.h>
#include "MqttLogSettings.h"

/**
 * @brief What to log when the settings of the MQTT output change (US-168), as SyslogChange.h
 * does for syslog. Pure logic, native tests.
 *
 * - to_old: published straight to the log topic before the output is turned off, because
 *   after it the broker gets nothing more.
 * - to_new: logged as a notice (AppLogger::logNotice) once the new settings apply: notices
 *   pass the level, the rate limit and the tag() rule, so they reach the broker too.
 * - local: an ordinary [MQTT] line, which stays in the System Log and goes to syslog only;
 *   used at boot and when the output stays off.
 * who is the Web UI user; empty at boot, when the saved settings are loaded.
 */
struct MqttLogChangeLog {
    String to_old;
    String to_new;
    String local;
};

inline String mqttLogSummary(const MqttLogSettings& s) {
    return String(logLevelName(s.min_level)) + " and above, max " + String(s.rate) + " lines/s";
}

inline MqttLogChangeLog planMqttLogChange(const MqttLogSettings& old_s, const MqttLogSettings& new_s,
                                          const String& who) {
    MqttLogChangeLog out;
    if (who.length() == 0) {
        if (new_s.enabled) out.local = String("[MQTT] Log sending on: ") + mqttLogSummary(new_s);
        return out;
    }
    const String by = String(" by '") + who + "'";
    if (!old_s.enabled && !new_s.enabled) {
        out.local = String("[MQTT] Log settings saved") + by + " (log sending off)";
        return out;
    }
    if (old_s.enabled && !new_s.enabled) {
        out.to_old = String("[MQTT] Log sending disabled") + by;
        out.local = out.to_old;
        return out;
    }
    if (!old_s.enabled) {
        out.to_new = String("[MQTT] Log sending enabled") + by + ": " + mqttLogSummary(new_s);
        return out;
    }
    String changes;
    if (old_s.min_level != new_s.min_level) {
        changes = String("minimum level ") + logLevelName(old_s.min_level) + " -> " + logLevelName(new_s.min_level);
    }
    if (old_s.rate != new_s.rate) {
        if (changes.length() > 0) changes += ", ";
        changes += String("max lines/s ") + String(old_s.rate) + " -> " + String(new_s.rate);
    }
    if (changes.length() > 0) out.to_new = String("[MQTT] Log settings changed") + by + ": " + changes;
    return out;
}

#endif  // MQTT_LOG_CHANGE_H
