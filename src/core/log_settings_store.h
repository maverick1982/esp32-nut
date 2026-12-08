#ifndef CORE_LOG_SETTINGS_STORE_H
#define CORE_LOG_SETTINGS_STORE_H

#include "SyslogSettings.h"
#include "MqttLogSettings.h"

/**
 * Remote logging settings (issue #69), kept in the NVS namespace "logout": syslog, and the
 * MQTT output (US-168; the broker is in its own namespace, MqttSettingsStore). load() gives
 * the defaults for missing keys and sanitizes the stored values.
 */
class LogSettingsStore {
public:
    SyslogSettings loadSyslog();
    bool saveSyslog(const SyslogSettings& settings);
    MqttLogSettings loadMqttLog();
    bool saveMqttLog(const MqttLogSettings& settings);
};

#endif // CORE_LOG_SETTINGS_STORE_H
