#ifndef CORE_MQTT_SETTINGS_STORE_H
#define CORE_MQTT_SETTINGS_STORE_H

#include "MqttSettings.h"
#include "MqttStateSettings.h"
#include "MqttDiscoverySettings.h"

/**
 * MQTT broker settings of the MQTT tab (US-168), kept in their own NVS namespace "mqtt",
 * separate from config_json: they survive an OTA update and apply without a restart.
 * load() gives the defaults for missing keys (base topic: default_base) and sanitizes the
 * stored values. The base topic is stored only when it differs from default_base
 * (storedBaseTopic()). The password is stored and never logged.
 * The UPS state settings of the same tab (US-169) and the Home Assistant discovery (US-170)
 * share the namespace, with their own keys.
 */
class MqttSettingsStore {
public:
    MqttSettings load(const String& default_base);
    bool save(const MqttSettings& settings, const String& default_base);
    MqttStateSettings loadState();
    bool saveState(const MqttStateSettings& settings);
    MqttDiscoverySettings loadDiscovery();
    bool saveDiscovery(const MqttDiscoverySettings& settings);
};

#endif // CORE_MQTT_SETTINGS_STORE_H
