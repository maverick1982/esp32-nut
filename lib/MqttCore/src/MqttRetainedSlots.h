#ifndef MQTT_RETAINED_SLOTS_H
#define MQTT_RETAINED_SLOTS_H

#include <Arduino.h>
#include "MqttTopics.h"

/**
 * @brief The last payload of each UPS state topic (US-169). Pure logic, native tests; the
 * adapter (MqttConnection) guards it with a mutex.
 *
 * The publisher (loopTask) posts a payload; the owner task of the client sends what is due
 * and marks it sent, so the loopTask never calls esp-mqtt. Every topic is retained, so after
 * a (re)connection everything that has a payload is sent again: a broker restarted without
 * persistence gets the last values at once. A message esp-mqtt refuses (outbox full) is
 * tried again after a second, or at once when a newer payload arrives. The generation
 * tells a send apart from a newer post that came in meanwhile.
 */
enum class MqttSlot : uint8_t { UpsConnected = 0, Status = 1, State = 2 };

static const uint8_t MQTT_SLOT_COUNT = 3;
static const uint32_t MQTT_SLOT_RETRY_MS = 1000;

inline String mqttSlotTopic(const String& base, MqttSlot slot) {
    switch (slot) {
    case MqttSlot::UpsConnected: return mqttUpsConnectedTopic(base);
    case MqttSlot::Status: return mqttStatusTopic(base);
    case MqttSlot::State: return mqttStateTopic(base);
    }
    return String("");
}

// QoS 1 for the topics that change seldom and matter (status, ups_connected); 0 for the
// large JSON, which comes again at the next interval
inline int mqttSlotQos(MqttSlot slot) {
    return slot == MqttSlot::State ? 0 : 1;
}

class MqttRetainedSlots {
public:
    MqttRetainedSlots() {
        for (Entry& e : _e) e.gen = 0;
        clear();
    }

    void post(MqttSlot slot, const String& payload) {
        Entry& e = _e[(uint8_t)slot];
        e.payload = payload;
        e.has = true;
        e.due = true;
        e.retry_at_set = false;
        e.gen++;
    }

    // The first slot due at now, in topic order; gen goes back to sent()
    bool nextDue(uint32_t now, MqttSlot& slot, uint32_t& gen) const {
        for (uint8_t i = 0; i < MQTT_SLOT_COUNT; i++) {
            const Entry& e = _e[i];
            if (!e.due) continue;
            // Signed difference: right across the millis() wrap
            if (e.retry_at_set && (int32_t)(now - e.retry_at) < 0) continue;
            slot = (MqttSlot)i;
            gen = e.gen;
            return true;
        }
        return false;
    }

    const String& payload(MqttSlot slot) const { return _e[(uint8_t)slot].payload; }

    // Handed to esp-mqtt. A payload posted after nextDue() stays due
    void sent(MqttSlot slot, uint32_t gen) {
        Entry& e = _e[(uint8_t)slot];
        if (e.gen != gen) return;
        e.due = false;
        e.retry_at_set = false;
    }

    void refused(MqttSlot slot, uint32_t now) {
        Entry& e = _e[(uint8_t)slot];
        e.retry_at = now + MQTT_SLOT_RETRY_MS;
        e.retry_at_set = true;
    }

    // A new session with the broker
    void reconnected() {
        for (Entry& e : _e) {
            if (!e.has) continue;
            e.due = true;
            e.retry_at_set = false;
        }
    }

    // Nothing left to send on this topic, not even after a reconnection. gen keeps growing: a
    // send still in flight from before must not match a payload posted after the drop
    void drop(MqttSlot slot) {
        Entry& e = _e[(uint8_t)slot];
        e.payload = String("");
        e.has = false;
        e.due = false;
        e.retry_at_set = false;
        e.retry_at = 0;
    }

    // The use was switched off, or the UPS was lost
    void clear() {
        for (uint8_t i = 0; i < MQTT_SLOT_COUNT; i++) drop((MqttSlot)i);
    }

private:
    struct Entry {
        String payload;
        bool has;
        bool due;
        bool retry_at_set;
        uint32_t retry_at;
        uint32_t gen;
    };
    Entry _e[MQTT_SLOT_COUNT];
};

#endif  // MQTT_RETAINED_SLOTS_H
