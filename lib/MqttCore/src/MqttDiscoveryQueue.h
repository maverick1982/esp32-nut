#ifndef MQTT_DISCOVERY_QUEUE_H
#define MQTT_DISCOVERY_QUEUE_H

#include <Arduino.h>
#include <vector>
#include "MqttDiscoveryTable.h"

/**
 * @brief What the Home Assistant discovery still has to send (US-170). Pure logic, native
 * tests; the lock is the caller's (MqttConnection).
 *
 * The configs of the wanted entities go out once, and again after every reconnection, so a
 * broker restarted without persistence gets them back. Nothing else is resent unless the
 * device changes (revision). What was published and is no longer wanted is removed with an
 * empty retained payload: an entity whose variable left, every entity under the old prefix
 * after a change of prefix, every entity when the discovery goes off. Removals stay due
 * across reconnections until sent, or until the user gives them up (US-174). A config handed
 * to esp-mqtt does not clear a newer one posted meanwhile (generation per entity, never reset).
 */
struct MqttDiscoveryTarget {
    bool active;        // discovery on and UPS state on
    String prefix;      // valid prefix (MqttDiscoverySettings.h)
    uint16_t mask;      // entities to publish (mqttDiscoveryMask)
    uint32_t revision;  // changes whenever the device data change: every config again
};

struct MqttDiscoveryItem {
    String prefix;
    uint8_t entity;
    bool remove;  // empty retained payload
    uint32_t gen;
};

static const uint32_t MQTT_DISCOVERY_RETRY_MS = 1000;

class MqttDiscoveryQueue {
public:
    MqttDiscoveryQueue() {
        for (uint32_t& g : _gen) g = 0;
    }

    void want(const MqttDiscoveryTarget& t) {
        if (!t.active) {
            if (_active) addRemoval(_prefix, _want | _published);
            _active = false;
            _want = _due = _published = 0;
            return;
        }
        if (!_active || t.prefix != _prefix) {
            if (_active) addRemoval(_prefix, _want | _published);
            cancelRemoval(t.prefix, t.mask);
            _active = true;
            _prefix = t.prefix;
            _want = t.mask;
            _published = 0;
            _revision = t.revision;
            markDue(_want);
            return;
        }
        const uint16_t gone = (_want | _published) & (uint16_t)~t.mask;
        if (gone) addRemoval(_prefix, gone);
        _published &= (uint16_t)~gone;
        _due &= t.mask;
        cancelRemoval(_prefix, t.mask);
        markDue(t.revision != _revision ? t.mask : (uint16_t)(t.mask & ~_want));
        _want = t.mask;
        _revision = t.revision;
    }

    // A new session with the broker
    void reconnected() {
        markDue(_want);
        _retry_set = false;
    }

    // Removals first, then the configs, in table order. A config that cannot go out holds the
    // later ones (retry in a second): they all carry the same device block, so they would fail
    // together anyway
    bool nextDue(uint32_t now, MqttDiscoveryItem& item) const {
        // Signed difference: right across the millis() wrap
        if (_retry_set && (int32_t)(now - _retry_at) < 0) return false;
        for (const Removal& r : _removals) {
            for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
                if (!(r.mask & (1u << i))) continue;
                item.prefix = r.prefix;
                item.entity = i;
                item.remove = true;
                item.gen = 0;
                return true;
            }
        }
        for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
            if (!(_due & (1u << i))) continue;
            item.prefix = _prefix;
            item.entity = i;
            item.remove = false;
            item.gen = _gen[i];
            return true;
        }
        return false;
    }

    // Handed to esp-mqtt
    void sent(const MqttDiscoveryItem& item) {
        _retry_set = false;
        const uint16_t b = (uint16_t)(1u << item.entity);
        if (item.remove) {
            for (size_t i = 0; i < _removals.size(); i++) {
                if (_removals[i].prefix != item.prefix) continue;
                _removals[i].mask &= (uint16_t)~b;
                if (_removals[i].mask == 0) _removals.erase(_removals.begin() + i);
                return;
            }
            return;
        }
        // A config of an older prefix or generation: the newer one stays due. An entity no
        // longer wanted: its removal, queued meanwhile, follows on the same topic
        if (!_active || item.prefix != _prefix || item.gen != _gen[item.entity] || !(_want & b)) return;
        _due &= (uint16_t)~b;
        _published |= b;
    }

    // esp-mqtt refused it (outbox full): nothing more for a second
    void refused(const MqttDiscoveryItem&, uint32_t now) {
        _retry_at = now + MQTT_DISCOVERY_RETRY_MS;
        _retry_set = true;
    }

    // A removal is still due: the client must not stop yet
    bool cleanupPending() const { return !_removals.empty(); }

    // US-174: the user gives the removals up (Web UI, broker not reachable). The wanted configs
    // stay; the entities left on the broker stay there until the discovery goes on and off
    // again. A removal already handed to esp-mqtt queues nothing again (sent(), refused()).
    // true when a removal was queued
    bool abandonRemovals() {
        const bool had = !_removals.empty();
        _removals.clear();
        return had;
    }

    // Entities whose config went out under the current prefix
    uint8_t published() const {
        uint8_t n = 0;
        for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
            if (_published & (1u << i)) n++;
        }
        return n;
    }

private:
    struct Removal {
        String prefix;
        uint16_t mask;
    };

    void markDue(uint16_t mask) {
        for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
            if (mask & (1u << i)) _gen[i]++;
        }
        _due |= mask;
    }

    void addRemoval(const String& prefix, uint16_t mask) {
        if (mask == 0) return;
        for (Removal& r : _removals) {
            if (r.prefix == prefix) {
                r.mask |= mask;
                return;
            }
        }
        _removals.push_back({ prefix, mask });
    }

    // The config about to go out on the same topic replaces the removal
    void cancelRemoval(const String& prefix, uint16_t mask) {
        for (size_t i = 0; i < _removals.size(); i++) {
            if (_removals[i].prefix != prefix) continue;
            _removals[i].mask &= (uint16_t)~mask;
            if (_removals[i].mask == 0) _removals.erase(_removals.begin() + i);
            return;
        }
    }

    bool _active = false;
    String _prefix;
    uint16_t _want = 0;
    uint16_t _due = 0;
    uint16_t _published = 0;
    uint32_t _revision = 0;
    uint32_t _gen[MQTT_DISCOVERY_ENTITIES];
    std::vector<Removal> _removals;
    bool _retry_set = false;
    uint32_t _retry_at = 0;
};

#endif  // MQTT_DISCOVERY_QUEUE_H
