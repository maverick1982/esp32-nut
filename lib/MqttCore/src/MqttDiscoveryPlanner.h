#ifndef MQTT_DISCOVERY_PLANNER_H
#define MQTT_DISCOVERY_PLANNER_H

#include <Arduino.h>
#include "MqttDiscoveryQueue.h"
#include "MqttDiscoverySettings.h"
#include "MqttDiscoveryTable.h"

/**
 * @brief When the Home Assistant discovery hands a new target to the connection (US-170).
 * Pure logic, native tests; MqttDiscoveryPublisher is its adapter in the loopTask.
 *
 * Active only with the discovery on and the UPS state on. The entities and the device come
 * from the copies of the UPS variables, kept also while inactive, so switching on posts at
 * once. A target is posted only when something the broker sees changes: on/off, the prefix
 * while active, the entities, the device (a new revision: every config again). Without a link
 * the host name and the address are empty: the last known ones stay, so a Wi-Fi drop does not
 * resend every config twice.
 */
class MqttDiscoveryPlanner {
public:
    // true with out set: post it
    bool configure(const MqttDiscoverySettings& settings, bool state_enabled, MqttDiscoveryTarget& out) {
        const bool was_active = _active;
        const String old_prefix = _settings.prefix;
        _settings = sanitize(settings);
        _active = _settings.enabled && state_enabled;
        const bool changed = _active != was_active || (_active && _settings.prefix != old_prefix);
        // On without the variables: the first copy posts
        if (!changed || (_active && !_have_values)) return false;
        out = target();
        return true;
    }

    // true with out set: post it
    bool stateValues(const MqttDiscoveryIdentity& identity, const MqttStateValue* values, size_t n,
                     MqttDiscoveryTarget& out) {
        MqttDiscoveryIdentity id = identity;
        if (_have_values && id.url.length() == 0) {
            id.name = _device.id.name;
            id.url = _device.id.url;
        }
        const MqttDiscoveryDevice device = mqttDiscoveryDevice(id, values, n);
        const uint16_t mask = mqttDiscoveryMask(values, n);
        const bool device_changed = !_have_values || !device.sameAs(_device);
        if (!device_changed && mask == _mask) return false;
        if (device_changed) _revision++;
        _device = device;
        _mask = mask;
        _have_values = true;
        if (!_active) return false;
        out = target();
        return true;
    }

    bool active() const { return _active; }
    const MqttDiscoverySettings& settings() const { return _settings; }
    const MqttDiscoveryDevice& device() const { return _device; }

private:
    MqttDiscoveryTarget target() const {
        MqttDiscoveryTarget t;
        t.active = _active;
        t.prefix = _settings.prefix;
        t.mask = _mask;
        t.revision = _revision;
        return t;
    }

    MqttDiscoverySettings _settings = mqttDiscoveryDefaults();
    bool _active = false;
    bool _have_values = false;
    uint16_t _mask = 0;
    MqttDiscoveryDevice _device;
    uint32_t _revision = 0;
};

#endif  // MQTT_DISCOVERY_PLANNER_H
