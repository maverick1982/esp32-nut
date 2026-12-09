#include "MqttDiscoveryTable.h"

static const MqttDiscoveryEntity ENTITIES[MQTT_DISCOVERY_ENTITIES] = {
    { "sensor", "battery_charge", "Battery charge", "battery.charge", nullptr, "%", "battery", "measurement" },
    { "sensor", "battery_runtime", "Battery runtime", "battery.runtime", nullptr, "s", "duration", "measurement" },
    { "sensor", "battery_voltage", "Battery voltage", "battery.voltage", nullptr, "V", "voltage", "measurement" },
    { "sensor", "input_voltage", "Input voltage", "input.voltage", nullptr, "V", "voltage", "measurement" },
    { "sensor", "output_voltage", "Output voltage", "output.voltage", nullptr, "V", "voltage", "measurement" },
    { "sensor", "load", "Load", "ups.load", nullptr, "%", nullptr, "measurement" },
    { "sensor", "real_power", "Real power", "ups.realpower", nullptr, "W", "power", "measurement" },
    { "sensor", "temperature", "Temperature", "ups.temperature", nullptr, "\xC2\xB0" "C", "temperature",
      "measurement" },
    { "sensor", "status", "Status", nullptr, nullptr, nullptr, nullptr, nullptr },
    { "binary_sensor", "on_battery", "On battery", nullptr, "OB", nullptr, nullptr, nullptr },
    // device_class battery: on means low
    { "binary_sensor", "low_battery", "Low battery", nullptr, "LB", nullptr, "battery", nullptr },
};

const MqttDiscoveryEntity& mqttDiscoveryEntity(uint8_t index) {
    return ENTITIES[index < MQTT_DISCOVERY_ENTITIES ? index : 0];
}

static const MqttStateValue* findValue(const MqttStateValue* values, size_t n, const char* name) {
    for (size_t i = 0; i < n; i++) {
        if (values[i].name == name) return &values[i];
    }
    return nullptr;
}

uint16_t mqttDiscoveryMask(const MqttStateValue* values, size_t n) {
    uint16_t mask = 0;
    for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
        const char* var = ENTITIES[i].var;
        if (!var || findValue(values, n, var)) mask |= (uint16_t)(1u << i);
    }
    return mask;
}

static String firstValue(const MqttStateValue* values, size_t n, const char* a, const char* b) {
    const MqttStateValue* v = findValue(values, n, a);
    if (!v || v->value.length() == 0) v = findValue(values, n, b);
    return v ? v->value : String("");
}

MqttDiscoveryDevice mqttDiscoveryDevice(const MqttDiscoveryIdentity& identity, const MqttStateValue* values, size_t n) {
    MqttDiscoveryDevice d;
    d.id = identity;
    d.mfr = firstValue(values, n, "device.mfr", "ups.mfr");
    d.model = firstValue(values, n, "device.model", "ups.model");
    return d;
}

String mqttDiscoveryTopic(const String& prefix, uint8_t entity, const String& node_id) {
    const MqttDiscoveryEntity& e = mqttDiscoveryEntity(entity);
    return prefix + "/" + e.component + "/" + node_id + "/" + e.object_id + "/config";
}
