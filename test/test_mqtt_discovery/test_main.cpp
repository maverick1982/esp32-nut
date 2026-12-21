#include <unity.h>
#include <ArduinoJson.h>
#include <string.h>
#include <string>
#include <vector>
#include "MqttDiscoverySettings.h"
#include "MqttDiscoveryTable.h"
#include "MqttDiscoveryJson.h"
#include "MqttDiscoveryQueue.h"
#include "MqttDiscoveryPlanner.h"

// Home Assistant discovery (US-170, issue #69): settings, entity table, config payloads,
// queue of the configs to send and to remove

static const String BASE("esp32-nut/ESP32-S3-D2F3B4");
static const String NODE("ESP32-S3-D2F3B4");

void setUp(void) {}
void tearDown(void) {}

static uint8_t entityIndex(const char* object_id) {
    for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
        if (strcmp(mqttDiscoveryEntity(i).object_id, object_id) == 0) return i;
    }
    TEST_FAIL_MESSAGE(object_id);
    return 0;
}

static uint16_t bit(const char* object_id) {
    return (uint16_t)(1u << entityIndex(object_id));
}

// Status and the two binary sensors: published whatever the UPS exposes
static uint16_t alwaysBits() {
    return bit("status") | bit("on_battery") | bit("low_battery");
}

// ---------------------------------------------------------------- settings

void test_settings_defaults(void) {
    const MqttDiscoverySettings d = mqttDiscoveryDefaults();
    TEST_ASSERT_FALSE(d.enabled);
    TEST_ASSERT_EQUAL_STRING("homeassistant", d.prefix.c_str());
}

void test_prefix_rules_follow_the_base_topic(void) {
    TEST_ASSERT_TRUE(validDiscoveryPrefix("homeassistant"));
    TEST_ASSERT_TRUE(validDiscoveryPrefix("ha/discovery"));
    TEST_ASSERT_FALSE(validDiscoveryPrefix(""));
    TEST_ASSERT_FALSE(validDiscoveryPrefix("ha/#"));
    TEST_ASSERT_FALSE(validDiscoveryPrefix("a+b"));
    TEST_ASSERT_FALSE(validDiscoveryPrefix("a\tb"));
    String max(""), over("");
    for (int i = 0; i < 64; i++) max += "a";
    over = max + "a";
    TEST_ASSERT_TRUE(validDiscoveryPrefix(max));
    TEST_ASSERT_FALSE(validDiscoveryPrefix(over));
}

void test_sanitize_restores_the_default_prefix(void) {
    MqttDiscoverySettings s = { true, String("bad#") };
    s = sanitize(s);
    TEST_ASSERT_TRUE(s.enabled);
    TEST_ASSERT_EQUAL_STRING("homeassistant", s.prefix.c_str());
}

void test_change_lines(void) {
    const MqttDiscoverySettings off = mqttDiscoveryDefaults();
    MqttDiscoverySettings on = off;
    on.enabled = true;
    MqttDiscoverySettings moved = on;
    moved.prefix = "ha";
    TEST_ASSERT_EQUAL_STRING("[MQTT] Home Assistant discovery enabled by 'admin': prefix homeassistant",
                             mqttDiscoveryChangeLine(off, on, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] Home Assistant discovery disabled by 'admin'",
                             mqttDiscoveryChangeLine(on, off, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] Home Assistant discovery prefix changed by 'admin': homeassistant -> ha",
                             mqttDiscoveryChangeLine(on, moved, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("", mqttDiscoveryChangeLine(on, on, "admin").c_str());
}

void test_abandon_line(void) {
    TEST_ASSERT_EQUAL_STRING("[MQTT] Home Assistant entity removal given up by 'admin'",
                             mqttDiscoveryAbandonLine("admin").c_str());
}

// ---------------------------------------------------------------- table

void test_table_has_the_sensors_of_the_spec(void) {
    TEST_ASSERT_EQUAL(11, MQTT_DISCOVERY_ENTITIES);
    const char* vars[] = { "battery.charge", "battery.runtime", "battery.voltage", "input.voltage",
                           "output.voltage", "ups.load", "ups.realpower", "ups.temperature" };
    for (const char* v : vars) {
        bool found = false;
        for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
            const char* var = mqttDiscoveryEntity(i).var;
            if (var && strcmp(var, v) == 0) found = true;
        }
        TEST_ASSERT_TRUE_MESSAGE(found, v);
    }
    TEST_ASSERT_EQUAL_STRING("binary_sensor", mqttDiscoveryEntity(entityIndex("on_battery")).component);
    TEST_ASSERT_EQUAL_STRING("binary_sensor", mqttDiscoveryEntity(entityIndex("low_battery")).component);
    TEST_ASSERT_EQUAL_STRING("sensor", mqttDiscoveryEntity(entityIndex("status")).component);
}

void test_mask_only_the_variables_the_ups_exposes(void) {
    std::vector<MqttStateValue> v = {
        { "battery.charge", "100", true }, { "device.mfr", "EATON", false }, { "ups.load", "4", true },
        { "ups.status", "OL", false },
    };
    TEST_ASSERT_EQUAL_HEX16(bit("battery_charge") | bit("load") | alwaysBits(),
                            mqttDiscoveryMask(v.data(), v.size()));
    TEST_ASSERT_EQUAL_HEX16(alwaysBits(), mqttDiscoveryMask(nullptr, 0));
}

static MqttDiscoveryIdentity identity() {
    MqttDiscoveryIdentity id;
    id.device_id = NODE;
    id.name = "esp32-nut";
    id.url = "http://192.168.1.126/";
    id.sw = "1.15.0";
    return id;
}

void test_device_uses_device_then_ups_names(void) {
    std::vector<MqttStateValue> both = {
        { "device.mfr", "EATON", false }, { "device.model", "Eaton 3S", false },
        { "ups.mfr", "Other", false }, { "ups.model", "Other 1", false },
    };
    MqttDiscoveryDevice d = mqttDiscoveryDevice(identity(), both.data(), both.size());
    TEST_ASSERT_EQUAL_STRING("EATON", d.mfr.c_str());
    TEST_ASSERT_EQUAL_STRING("Eaton 3S", d.model.c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut", d.id.name.c_str());

    std::vector<MqttStateValue> ups = { { "ups.mfr", "APC", false }, { "ups.model", "Back-UPS", false } };
    d = mqttDiscoveryDevice(identity(), ups.data(), ups.size());
    TEST_ASSERT_EQUAL_STRING("APC", d.mfr.c_str());
    TEST_ASSERT_EQUAL_STRING("Back-UPS", d.model.c_str());

    d = mqttDiscoveryDevice(identity(), nullptr, 0);
    TEST_ASSERT_EQUAL_STRING("", d.mfr.c_str());
    TEST_ASSERT_EQUAL_STRING("", d.model.c_str());
}

void test_device_comparison(void) {
    MqttDiscoveryDevice a = mqttDiscoveryDevice(identity(), nullptr, 0);
    MqttDiscoveryDevice b = a;
    TEST_ASSERT_TRUE(a.sameAs(b));
    b.id.url = "http://192.168.1.127/";
    TEST_ASSERT_FALSE(a.sameAs(b));
    b = a;
    b.model = "X";
    TEST_ASSERT_FALSE(a.sameAs(b));
}

void test_topics(void) {
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/ESP32-S3-D2F3B4/battery_charge/config",
                             mqttDiscoveryTopic("homeassistant", entityIndex("battery_charge"), NODE).c_str());
    TEST_ASSERT_EQUAL_STRING("ha/binary_sensor/ESP32-S3-D2F3B4/on_battery/config",
                             mqttDiscoveryTopic("ha", entityIndex("on_battery"), NODE).c_str());
}

// ---------------------------------------------------------------- JSON

static MqttDiscoveryDevice eaton() {
    std::vector<MqttStateValue> v = { { "device.mfr", "EATON", false }, { "device.model", "Eaton 3S", false } };
    return mqttDiscoveryDevice(identity(), v.data(), v.size());
}

static JsonDocument config(const MqttDiscoveryDevice& d, const char* object_id) {
    char out[MQTT_DISCOVERY_JSON_MAX];
    const size_t n = formatDiscoveryConfig(d, BASE, entityIndex(object_id), out, sizeof(out));
    TEST_ASSERT_TRUE_MESSAGE(n > 0, object_id);
    TEST_ASSERT_EQUAL(strlen(out), n);
    JsonDocument doc;
    TEST_ASSERT_TRUE_MESSAGE(deserializeJson(doc, out) == DeserializationError::Ok, out);
    return doc;
}

void test_sensor_config(void) {
    JsonDocument doc = config(eaton(), "battery_charge");
    TEST_ASSERT_EQUAL_STRING("Battery charge", doc["name"]);
    TEST_ASSERT_EQUAL_STRING("ESP32-S3-D2F3B4_battery_charge", doc["unique_id"]);
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-D2F3B4/state", doc["state_topic"]);
    TEST_ASSERT_EQUAL_STRING("{{ value_json['battery.charge'] }}", doc["value_template"]);
    TEST_ASSERT_EQUAL_STRING("%", doc["unit_of_measurement"]);
    TEST_ASSERT_EQUAL_STRING("battery", doc["device_class"]);
    TEST_ASSERT_EQUAL_STRING("measurement", doc["state_class"]);
    TEST_ASSERT_TRUE(doc["object_id"].isNull());
}

void test_load_has_no_device_class(void) {
    JsonDocument doc = config(eaton(), "load");
    TEST_ASSERT_TRUE(doc["device_class"].isNull());
    TEST_ASSERT_EQUAL_STRING("%", doc["unit_of_measurement"]);
}

void test_availability_needs_both_topics(void) {
    JsonDocument doc = config(eaton(), "battery_runtime");
    TEST_ASSERT_EQUAL_STRING("all", doc["availability_mode"]);
    JsonArray a = doc["availability"];
    TEST_ASSERT_EQUAL(2, (int)a.size());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-D2F3B4/availability", a[0]["topic"]);
    TEST_ASSERT_EQUAL_STRING("online", a[0]["payload_available"]);
    TEST_ASSERT_EQUAL_STRING("offline", a[0]["payload_not_available"]);
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-D2F3B4/ups_connected", a[1]["topic"]);
    TEST_ASSERT_EQUAL_STRING("true", a[1]["payload_available"]);
    TEST_ASSERT_EQUAL_STRING("false", a[1]["payload_not_available"]);
}

void test_device_block(void) {
    JsonDocument doc = config(eaton(), "input_voltage");
    JsonObject d = doc["device"];
    TEST_ASSERT_EQUAL(1, (int)d["identifiers"].size());
    TEST_ASSERT_EQUAL_STRING("ESP32-S3-D2F3B4", d["identifiers"][0]);
    TEST_ASSERT_EQUAL_STRING("esp32-nut", d["name"]);
    TEST_ASSERT_EQUAL_STRING("EATON", d["manufacturer"]);
    TEST_ASSERT_EQUAL_STRING("Eaton 3S", d["model"]);
    TEST_ASSERT_EQUAL_STRING("1.15.0", d["sw_version"]);
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.126/", d["configuration_url"]);

    JsonDocument bare = config(mqttDiscoveryDevice(identity(), nullptr, 0), "input_voltage");
    TEST_ASSERT_TRUE(bare["device"]["manufacturer"].isNull());
    TEST_ASSERT_TRUE(bare["device"]["model"].isNull());
}

void test_status_and_binary_sensors(void) {
    JsonDocument status = config(eaton(), "status");
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-D2F3B4/status", status["state_topic"]);
    TEST_ASSERT_TRUE(status["value_template"].isNull());
    TEST_ASSERT_TRUE(status["unit_of_measurement"].isNull());

    JsonDocument ob = config(eaton(), "on_battery");
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-D2F3B4/status", ob["state_topic"]);
    TEST_ASSERT_EQUAL_STRING("{{ 'ON' if 'OB' in value.split() else 'OFF' }}", ob["value_template"]);
    TEST_ASSERT_TRUE(ob["device_class"].isNull());

    JsonDocument lb = config(eaton(), "low_battery");
    TEST_ASSERT_EQUAL_STRING("{{ 'ON' if 'LB' in value.split() else 'OFF' }}", lb["value_template"]);
    TEST_ASSERT_EQUAL_STRING("battery", lb["device_class"]);
    TEST_ASSERT_TRUE(lb["state_class"].isNull());
}

void test_names_are_escaped(void) {
    MqttDiscoveryIdentity id = identity();
    id.name = "ups \"rack\"";
    std::vector<MqttStateValue> v = { { "device.model", "A\\B", false } };
    JsonDocument doc = config(mqttDiscoveryDevice(id, v.data(), v.size()), "battery_charge");
    TEST_ASSERT_EQUAL_STRING("ups \"rack\"", doc["device"]["name"]);
    TEST_ASSERT_EQUAL_STRING("A\\B", doc["device"]["model"]);
}

void test_config_never_truncated(void) {
    char tiny[64] = { 'x' };
    TEST_ASSERT_EQUAL(0, (int)formatDiscoveryConfig(eaton(), BASE, entityIndex("status"), tiny, sizeof(tiny)));
    TEST_ASSERT_EQUAL('\0', tiny[0]);
}

void test_longest_fields_fit(void) {
    MqttDiscoveryIdentity id = identity();
    String longest(""), base("");
    for (int i = 0; i < 63; i++) longest += "h";
    for (int i = 0; i < 64; i++) base += "b";
    id.name = longest;
    id.url = String("http://") + longest + "/";
    std::vector<MqttStateValue> v = { { "device.mfr", longest, false }, { "device.model", longest, false } };
    const MqttDiscoveryDevice d = mqttDiscoveryDevice(id, v.data(), v.size());
    char out[4096];
    size_t largest = 0;
    for (uint8_t i = 0; i < MQTT_DISCOVERY_ENTITIES; i++) {
        const size_t n = formatDiscoveryConfig(d, base, i, out, sizeof(out));
        TEST_ASSERT_TRUE_MESSAGE(n > 0, mqttDiscoveryEntity(i).object_id);
        if (n > largest) largest = n;
    }
    char msg[64];
    snprintf(msg, sizeof(msg), "largest config with the longest fields: %u bytes", (unsigned)largest);
    TEST_MESSAGE(msg);
    TEST_ASSERT_LESS_THAN(MQTT_DISCOVERY_JSON_MAX, largest);
}

// ---------------------------------------------------------------- queue

struct Sent {
    std::string prefix;
    std::string object_id;
    bool remove;
};

// Sends everything due at now, as the log task does
static std::vector<Sent> drain(MqttDiscoveryQueue& q, uint32_t now = 0) {
    std::vector<Sent> out;
    MqttDiscoveryItem item;
    while (q.nextDue(now, item)) {
        out.push_back({ item.prefix.c_str(), mqttDiscoveryEntity(item.entity).object_id, item.remove });
        q.sent(item);
        TEST_ASSERT_TRUE(out.size() < 64);
    }
    return out;
}

static size_t count(const std::vector<Sent>& s, bool remove, const char* prefix) {
    size_t n = 0;
    for (const Sent& x : s) {
        if (x.remove == remove && x.prefix == prefix) n++;
    }
    return n;
}

static MqttDiscoveryTarget target(bool active, const char* prefix, uint16_t mask, uint32_t revision = 1) {
    MqttDiscoveryTarget t;
    t.active = active;
    t.prefix = prefix;
    t.mask = mask;
    t.revision = revision;
    return t;
}

void test_queue_sends_every_wanted_config_once(void) {
    MqttDiscoveryQueue q;
    const uint16_t mask = bit("battery_charge") | alwaysBits();
    q.want(target(true, "homeassistant", mask));
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(4, (int)s.size());
    TEST_ASSERT_EQUAL(4, (int)count(s, false, "homeassistant"));
    TEST_ASSERT_EQUAL(4, (int)q.published());
    q.want(target(true, "homeassistant", mask));
    TEST_ASSERT_EQUAL(0, (int)drain(q).size());
}

void test_queue_reconnection_sends_again(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.reconnected();
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), false, "homeassistant"));
}

void test_queue_removes_a_variable_that_left(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", bit("battery_charge") | bit("load") | alwaysBits()));
    drain(q);
    q.want(target(true, "homeassistant", bit("battery_charge") | alwaysBits()));
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(1, (int)s.size());
    TEST_ASSERT_TRUE(s[0].remove);
    TEST_ASSERT_EQUAL_STRING("load", s[0].object_id.c_str());
    TEST_ASSERT_EQUAL(4, (int)q.published());
}

void test_queue_new_device_sends_everything(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits(), 1));
    drain(q);
    q.want(target(true, "homeassistant", alwaysBits(), 2));
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), false, "homeassistant"));
}

void test_queue_prefix_change_moves_the_entities(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(true, "ha", alwaysBits()));
    TEST_ASSERT_TRUE(q.cleanupPending());
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(3, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "ha"));
    TEST_ASSERT_FALSE(q.cleanupPending());
}

void test_queue_off_removes_everything(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", bit("temperature") | alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    TEST_ASSERT_TRUE(q.cleanupPending());
    TEST_ASSERT_EQUAL(0, (int)q.published());
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(4, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(4, (int)s.size());
    TEST_ASSERT_FALSE(q.cleanupPending());
    q.reconnected();
    TEST_ASSERT_EQUAL(0, (int)drain(q).size());
}

void test_queue_back_on_before_the_removal_cancels_it(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    q.want(target(true, "homeassistant", alwaysBits()));
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(0, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "homeassistant"));
    TEST_ASSERT_FALSE(q.cleanupPending());
}

void test_queue_refused_waits_a_second(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    MqttDiscoveryItem item;
    const uint32_t now = 0xFFFFFF00u;  // across the millis() wrap
    TEST_ASSERT_TRUE(q.nextDue(now, item));
    q.refused(item, now);
    TEST_ASSERT_FALSE(q.nextDue(now + 999, item));
    TEST_ASSERT_TRUE(q.nextDue(now + 1000, item));
}

void test_queue_send_in_flight_across_a_change(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits(), 1));
    MqttDiscoveryItem item;
    TEST_ASSERT_TRUE(q.nextDue(0, item));
    // The device changes while the config of the old one is being sent
    q.want(target(true, "homeassistant", alwaysBits(), 2));
    q.sent(item);
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), false, "homeassistant"));
}

void test_queue_inactive_sends_nothing(void) {
    MqttDiscoveryQueue q;
    TEST_ASSERT_EQUAL(0, (int)drain(q).size());
    q.want(target(false, "homeassistant", 0));
    TEST_ASSERT_EQUAL(0, (int)drain(q).size());
    TEST_ASSERT_FALSE(q.cleanupPending());
}

void test_queue_config_in_flight_when_the_entity_leaves(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", bit("load") | alwaysBits()));
    MqttDiscoveryItem item;
    TEST_ASSERT_TRUE(q.nextDue(0, item));
    TEST_ASSERT_EQUAL_STRING("load", mqttDiscoveryEntity(item.entity).object_id);
    // The UPS stops exposing ups.load while its config is being sent
    q.want(target(true, "homeassistant", alwaysBits()));
    q.sent(item);
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(1, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)q.published());
}

void test_queue_config_in_flight_then_off(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    MqttDiscoveryItem item;
    TEST_ASSERT_TRUE(q.nextDue(0, item));
    q.want(target(false, "homeassistant", 0));
    q.sent(item);
    TEST_ASSERT_TRUE(q.cleanupPending());
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(3, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(0, (int)count(s, false, "homeassistant"));
    TEST_ASSERT_EQUAL(0, (int)q.published());
}

void test_queue_removal_in_flight_then_back_on(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    MqttDiscoveryItem item;
    TEST_ASSERT_TRUE(q.nextDue(0, item));
    TEST_ASSERT_TRUE(item.remove);
    q.want(target(true, "homeassistant", alwaysBits()));
    q.sent(item);
    // The removal reaches the broker first, then every config again
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(0, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "homeassistant"));
    TEST_ASSERT_FALSE(q.cleanupPending());
}

void test_queue_entity_back_before_its_removal(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", bit("load") | alwaysBits()));
    drain(q);
    q.want(target(true, "homeassistant", alwaysBits()));
    q.want(target(true, "homeassistant", bit("load") | alwaysBits()));
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(1, (int)s.size());
    TEST_ASSERT_FALSE(s[0].remove);
    TEST_ASSERT_EQUAL_STRING("load", s[0].object_id.c_str());
    TEST_ASSERT_EQUAL(4, (int)q.published());
}

void test_queue_prefix_back_and_forth(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "a", alwaysBits()));
    drain(q);
    q.want(target(true, "b", alwaysBits()));
    q.want(target(true, "a", alwaysBits()));
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(0, (int)count(s, true, "a"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "a"));
    TEST_ASSERT_EQUAL(0, (int)count(s, false, "b"));
    TEST_ASSERT_FALSE(q.cleanupPending());
}

// US-174: the removals given up from the Web UI while the broker cannot be reached

void test_queue_abandon_drops_the_removals(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    TEST_ASSERT_TRUE(q.cleanupPending());
    TEST_ASSERT_TRUE(q.abandonRemovals());
    TEST_ASSERT_FALSE(q.cleanupPending());
    MqttDiscoveryItem item;
    TEST_ASSERT_FALSE(q.nextDue(0, item));
}

void test_queue_abandon_without_removals(void) {
    MqttDiscoveryQueue empty;
    TEST_ASSERT_FALSE(empty.abandonRemovals());
    MqttDiscoveryItem item;
    TEST_ASSERT_FALSE(empty.nextDue(0, item));

    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    TEST_ASSERT_FALSE(q.abandonRemovals());
    TEST_ASSERT_EQUAL(3, (int)q.published());
    TEST_ASSERT_EQUAL(0, (int)drain(q).size());
    q.reconnected();
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), false, "homeassistant"));
}

void test_queue_abandon_keeps_the_wanted_configs(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(true, "ha", alwaysBits()));
    TEST_ASSERT_TRUE(q.abandonRemovals());
    std::vector<Sent> s = drain(q);
    TEST_ASSERT_EQUAL(0, (int)count(s, true, "homeassistant"));
    TEST_ASSERT_EQUAL(3, (int)count(s, false, "ha"));
    TEST_ASSERT_EQUAL(3, (int)s.size());
    TEST_ASSERT_FALSE(q.cleanupPending());
}

void test_queue_abandon_with_a_removal_in_flight(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    MqttDiscoveryItem item;
    TEST_ASSERT_TRUE(q.nextDue(0, item));
    TEST_ASSERT_TRUE(item.remove);
    TEST_ASSERT_TRUE(q.abandonRemovals());
    // Handed to esp-mqtt before the request: its answer queues nothing again
    q.sent(item);
    TEST_ASSERT_FALSE(q.cleanupPending());
    q.refused(item, 0);
    TEST_ASSERT_FALSE(q.cleanupPending());
    TEST_ASSERT_FALSE(q.nextDue(5000, item));
}

void test_queue_after_abandon_works_as_before(void) {
    MqttDiscoveryQueue q;
    q.want(target(true, "homeassistant", alwaysBits()));
    drain(q);
    q.want(target(false, "homeassistant", 0));
    q.abandonRemovals();
    // On and off again with the broker reachable: the entities go away
    q.want(target(true, "homeassistant", alwaysBits()));
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), false, "homeassistant"));
    q.want(target(false, "homeassistant", 0));
    TEST_ASSERT_TRUE(q.cleanupPending());
    TEST_ASSERT_EQUAL(3, (int)count(drain(q), true, "homeassistant"));
    TEST_ASSERT_FALSE(q.cleanupPending());
}

// ---------------------------------------------------------------- planner

static MqttDiscoverySettings discoveryOn(const char* prefix = "homeassistant") {
    MqttDiscoverySettings s;
    s.enabled = true;
    s.prefix = prefix;
    return s;
}

static const std::vector<MqttStateValue>& eatonValues() {
    static const std::vector<MqttStateValue> v = {
        { "battery.charge", "100", true }, { "device.mfr", "EATON", false }, { "device.model", "Eaton 3S", false },
        { "ups.status", "OL", false },
    };
    return v;
}

void test_planner_posts_once_the_variables_are_known(void) {
    MqttDiscoveryPlanner p;
    MqttDiscoveryTarget t;
    // On, but nothing known yet: nothing to post
    TEST_ASSERT_FALSE(p.configure(discoveryOn(), true, t));
    TEST_ASSERT_TRUE(p.stateValues(identity(), eatonValues().data(), eatonValues().size(), t));
    TEST_ASSERT_TRUE(t.active);
    TEST_ASSERT_EQUAL_STRING("homeassistant", t.prefix.c_str());
    TEST_ASSERT_EQUAL_HEX16(bit("battery_charge") | alwaysBits(), t.mask);
    TEST_ASSERT_EQUAL_STRING("Eaton 3S", p.device().model.c_str());
    const uint32_t rev = t.revision;
    // The same copy again: nothing
    TEST_ASSERT_FALSE(p.stateValues(identity(), eatonValues().data(), eatonValues().size(), t));
    // A variable more: the same device
    std::vector<MqttStateValue> more = eatonValues();
    more.push_back({ "ups.load", "4", true });
    TEST_ASSERT_TRUE(p.stateValues(identity(), more.data(), more.size(), t));
    TEST_ASSERT_EQUAL_HEX16(bit("battery_charge") | bit("load") | alwaysBits(), t.mask);
    TEST_ASSERT_EQUAL_UINT32(rev, t.revision);
    // Another model: every config again
    more[2].value = "Eaton 5E";
    TEST_ASSERT_TRUE(p.stateValues(identity(), more.data(), more.size(), t));
    TEST_ASSERT_NOT_EQUAL(rev, t.revision);
}

void test_planner_needs_the_ups_state(void) {
    MqttDiscoveryPlanner p;
    MqttDiscoveryTarget t;
    TEST_ASSERT_FALSE(p.configure(discoveryOn(), false, t));
    TEST_ASSERT_FALSE(p.active());
    // Copies keep coming while inactive: kept, not posted
    TEST_ASSERT_FALSE(p.stateValues(identity(), eatonValues().data(), eatonValues().size(), t));
    // The UPS state on: posted at once
    TEST_ASSERT_TRUE(p.configure(discoveryOn(), true, t));
    TEST_ASSERT_TRUE(t.active);
    TEST_ASSERT_EQUAL_HEX16(bit("battery_charge") | alwaysBits(), t.mask);
    TEST_ASSERT_FALSE(p.configure(discoveryOn(), true, t));
    // The UPS state off: the removals
    TEST_ASSERT_TRUE(p.configure(discoveryOn(), false, t));
    TEST_ASSERT_FALSE(t.active);
    // The discovery off with the state on, from active: the removals too
    TEST_ASSERT_TRUE(p.configure(discoveryOn(), true, t));
    MqttDiscoverySettings off = discoveryOn();
    off.enabled = false;
    TEST_ASSERT_TRUE(p.configure(off, true, t));
    TEST_ASSERT_FALSE(t.active);
    TEST_ASSERT_FALSE(p.configure(off, false, t));
}

void test_planner_prefix_change(void) {
    MqttDiscoveryPlanner p;
    MqttDiscoveryTarget t;
    p.configure(discoveryOn(), true, t);
    p.stateValues(identity(), eatonValues().data(), eatonValues().size(), t);
    TEST_ASSERT_TRUE(p.configure(discoveryOn("ha"), true, t));
    TEST_ASSERT_EQUAL_STRING("ha", t.prefix.c_str());
    // Inactive: saved, nothing to post
    TEST_ASSERT_TRUE(p.configure(discoveryOn("ha"), false, t));
    TEST_ASSERT_FALSE(p.configure(discoveryOn("ha2"), false, t));
    TEST_ASSERT_EQUAL_STRING("ha2", p.settings().prefix.c_str());
    // An invalid prefix falls back to the default
    p.configure(discoveryOn("bad/#"), false, t);
    TEST_ASSERT_EQUAL_STRING("homeassistant", p.settings().prefix.c_str());
}

void test_planner_keeps_name_and_url_while_the_network_is_down(void) {
    MqttDiscoveryPlanner p;
    MqttDiscoveryTarget t;
    p.configure(discoveryOn(), true, t);
    p.stateValues(identity(), eatonValues().data(), eatonValues().size(), t);
    // No link: no name and no address, the last ones stay
    MqttDiscoveryIdentity down = identity();
    down.name = "";
    down.url = "";
    TEST_ASSERT_FALSE(p.stateValues(down, eatonValues().data(), eatonValues().size(), t));
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.126/", p.device().id.url.c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut", p.device().id.name.c_str());
    // Back with another address: every config again
    MqttDiscoveryIdentity moved = identity();
    moved.url = "http://192.168.1.127/";
    TEST_ASSERT_TRUE(p.stateValues(moved, eatonValues().data(), eatonValues().size(), t));
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.127/", p.device().id.url.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_settings_defaults);
    RUN_TEST(test_prefix_rules_follow_the_base_topic);
    RUN_TEST(test_sanitize_restores_the_default_prefix);
    RUN_TEST(test_change_lines);
    RUN_TEST(test_abandon_line);
    RUN_TEST(test_table_has_the_sensors_of_the_spec);
    RUN_TEST(test_mask_only_the_variables_the_ups_exposes);
    RUN_TEST(test_device_uses_device_then_ups_names);
    RUN_TEST(test_device_comparison);
    RUN_TEST(test_topics);
    RUN_TEST(test_sensor_config);
    RUN_TEST(test_load_has_no_device_class);
    RUN_TEST(test_availability_needs_both_topics);
    RUN_TEST(test_device_block);
    RUN_TEST(test_status_and_binary_sensors);
    RUN_TEST(test_names_are_escaped);
    RUN_TEST(test_config_never_truncated);
    RUN_TEST(test_longest_fields_fit);
    RUN_TEST(test_queue_sends_every_wanted_config_once);
    RUN_TEST(test_queue_reconnection_sends_again);
    RUN_TEST(test_queue_removes_a_variable_that_left);
    RUN_TEST(test_queue_new_device_sends_everything);
    RUN_TEST(test_queue_prefix_change_moves_the_entities);
    RUN_TEST(test_queue_off_removes_everything);
    RUN_TEST(test_queue_back_on_before_the_removal_cancels_it);
    RUN_TEST(test_queue_refused_waits_a_second);
    RUN_TEST(test_queue_send_in_flight_across_a_change);
    RUN_TEST(test_queue_inactive_sends_nothing);
    RUN_TEST(test_queue_config_in_flight_when_the_entity_leaves);
    RUN_TEST(test_queue_config_in_flight_then_off);
    RUN_TEST(test_queue_removal_in_flight_then_back_on);
    RUN_TEST(test_queue_entity_back_before_its_removal);
    RUN_TEST(test_queue_prefix_back_and_forth);
    RUN_TEST(test_queue_abandon_drops_the_removals);
    RUN_TEST(test_queue_abandon_without_removals);
    RUN_TEST(test_queue_abandon_keeps_the_wanted_configs);
    RUN_TEST(test_queue_abandon_with_a_removal_in_flight);
    RUN_TEST(test_queue_after_abandon_works_as_before);
    RUN_TEST(test_planner_posts_once_the_variables_are_known);
    RUN_TEST(test_planner_needs_the_ups_state);
    RUN_TEST(test_planner_prefix_change);
    RUN_TEST(test_planner_keeps_name_and_url_while_the_network_is_down);
    return UNITY_END();
}
