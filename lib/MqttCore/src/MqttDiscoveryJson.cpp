#include "MqttDiscoveryJson.h"
#include "MqttJsonWriter.h"
#include "MqttTopics.h"

static void key(MqttJsonWriter& w, const char* name, const char* value) {
    w.raw(",", 1);
    w.quoted(name);
    w.raw(":", 1);
    w.quoted(value);
}

// A key whose value may be missing: nothing at all then
static void optionalKey(MqttJsonWriter& w, const char* name, const char* value) {
    if (value && *value) key(w, name, value);
}

static void availability(MqttJsonWriter& w, const String& topic, const char* on, const char* off) {
    w.raw("{\"topic\":");
    w.quoted(topic.c_str());
    w.raw(",\"payload_available\":");
    w.quoted(on);
    w.raw(",\"payload_not_available\":");
    w.quoted(off);
    w.raw("}");
}

size_t formatDiscoveryConfig(const MqttDiscoveryDevice& device, const String& base, uint8_t entity, char* out,
                             size_t cap) {
    if (!out || cap == 0) return 0;
    const MqttDiscoveryEntity& e = mqttDiscoveryEntity(entity);
    MqttJsonWriter w(out, cap);

    w.raw("{\"name\":");
    w.quoted(e.name);
    key(w, "unique_id", (device.id.device_id + "_" + e.object_id).c_str());
    if (e.var) {
        key(w, "state_topic", mqttStateTopic(base).c_str());
        // A key with dots needs the brackets
        key(w, "value_template", (String("{{ value_json['") + e.var + "'] }}").c_str());
    } else {
        key(w, "state_topic", mqttStatusTopic(base).c_str());
        if (e.status_flag) {
            key(w, "value_template",
                (String("{{ 'ON' if '") + e.status_flag + "' in value.split() else 'OFF' }}").c_str());
        }
    }
    optionalKey(w, "unit_of_measurement", e.unit);
    optionalKey(w, "device_class", e.device_class);
    optionalKey(w, "state_class", e.state_class);

    w.raw(",\"availability_mode\":\"all\",\"availability\":[");
    availability(w, mqttAvailabilityTopic(base), "online", "offline");
    w.raw(",");
    availability(w, mqttUpsConnectedTopic(base), "true", "false");
    w.raw("]");

    w.raw(",\"device\":{\"identifiers\":[");
    w.quoted(device.id.device_id.c_str());
    w.raw("]");
    optionalKey(w, "name", device.id.name.c_str());
    optionalKey(w, "manufacturer", device.mfr.c_str());
    optionalKey(w, "model", device.model.c_str());
    optionalKey(w, "sw_version", device.id.sw.c_str());
    optionalKey(w, "configuration_url", device.id.url.c_str());
    w.raw("}}");
    return w.finish();
}
