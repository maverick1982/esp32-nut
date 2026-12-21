#include <unity.h>
#include <string>
#include "MqttSettings.h"
#include "MqttTopics.h"
#include "MqttSettingsChange.h"
#include "MqttRunRule.h"
#include "MqttStatus.h"
#include "MqttConnLog.h"
#include "MqttStateSettings.h"
#include "MqttStateJson.h"
#include "MqttStatePlan.h"
#include "MqttRetainedSlots.h"
#include <string.h>
#include <vector>

// MQTT core (US-168, issue #69): broker settings, topics, notice of a change, run rule of
// the client, connection status and error lines

static const String BASE("esp32-nut/ESP32-S3-A1B2C3");

static MqttSettings valid() {
    MqttSettings s = mqttDefaults(BASE);
    s.host = "192.168.1.10";
    s.username = "nut";
    s.password = "secret";
    return s;
}

void setUp(void) {}
void tearDown(void) {}

// --- settings ---

void test_defaults(void) {
    MqttSettings s = mqttDefaults(BASE);
    TEST_ASSERT_EQUAL_STRING("", s.host.c_str());
    TEST_ASSERT_EQUAL_UINT16(1883, s.port);
    TEST_ASSERT_EQUAL_STRING("", s.username.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.password.c_str());
    TEST_ASSERT_EQUAL_STRING(BASE.c_str(), s.base_topic.c_str());
    TEST_ASSERT_FALSE(mqttConfigured(s));
}

void test_valid_settings(void) {
    TEST_ASSERT_TRUE(validateMqttSettings(valid()) == MqttSettingsError::None);
    TEST_ASSERT_TRUE(mqttConfigured(valid()));
    MqttSettings s = valid();
    s.username = "";
    s.password = "";
    s.host = "mqtt.lan";
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::None);
}

void test_host_is_required_and_checked(void) {
    MqttSettings s = valid();
    s.host = "";
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Host);
    s.host = String(std::string(64, 'a').c_str());
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Host);
    s.host = "mqtt://broker";
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Host);
    s.host = String(std::string(63, 'a').c_str());
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::None);
}

void test_port_zero_is_refused(void) {
    MqttSettings s = valid();
    s.port = 0;
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Port);
    s.port = 65535;
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::None);
}

void test_base_topic_rules(void) {
    TEST_ASSERT_TRUE(validBaseTopic("esp32-nut/ESP32-S3-A1B2C3"));
    TEST_ASSERT_TRUE(validBaseTopic("home/ups 1"));
    TEST_ASSERT_TRUE(validBaseTopic(String(std::string(64, 't').c_str())));
    TEST_ASSERT_FALSE(validBaseTopic(""));
    TEST_ASSERT_FALSE(validBaseTopic(String(std::string(65, 't').c_str())));
    TEST_ASSERT_FALSE(validBaseTopic("home/+/ups"));
    TEST_ASSERT_FALSE(validBaseTopic("home/#"));
    TEST_ASSERT_FALSE(validBaseTopic("home/\nups"));
    MqttSettings s = valid();
    s.base_topic = "a/#";
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::BaseTopic);
}

void test_credentials_length(void) {
    MqttSettings s = valid();
    s.username = String(std::string(65, 'u').c_str());
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Username);
    s = valid();
    s.password = String(std::string(65, 'p').c_str());
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::Password);
    s.password = String(std::string(64, 'p').c_str());
    TEST_ASSERT_TRUE(validateMqttSettings(s) == MqttSettingsError::None);
}

void test_error_texts_and_fields(void) {
    TEST_ASSERT_EQUAL_STRING("Invalid host", mqttSettingsErrorText(MqttSettingsError::Host));
    TEST_ASSERT_EQUAL_STRING("Invalid port", mqttSettingsErrorText(MqttSettingsError::Port));
    TEST_ASSERT_EQUAL_STRING("Invalid base topic", mqttSettingsErrorText(MqttSettingsError::BaseTopic));
    TEST_ASSERT_EQUAL_STRING("Username too long", mqttSettingsErrorText(MqttSettingsError::Username));
    TEST_ASSERT_EQUAL_STRING("Password too long", mqttSettingsErrorText(MqttSettingsError::Password));
    TEST_ASSERT_EQUAL_STRING("host", mqttSettingsErrorField(MqttSettingsError::Host));
    TEST_ASSERT_EQUAL_STRING("port", mqttSettingsErrorField(MqttSettingsError::Port));
    TEST_ASSERT_EQUAL_STRING("base_topic", mqttSettingsErrorField(MqttSettingsError::BaseTopic));
    TEST_ASSERT_EQUAL_STRING("username", mqttSettingsErrorField(MqttSettingsError::Username));
    TEST_ASSERT_EQUAL_STRING("password", mqttSettingsErrorField(MqttSettingsError::Password));
}

void test_sanitize_corrupted_values(void) {
    MqttSettings s = { String("bad host"), 0, String(std::string(70, 'u').c_str()),
                       String(std::string(70, 'p').c_str()), String("a/#") };
    s = sanitize(s, BASE);
    TEST_ASSERT_EQUAL_STRING("", s.host.c_str());
    TEST_ASSERT_EQUAL_UINT16(1883, s.port);
    TEST_ASSERT_EQUAL_STRING("", s.username.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.password.c_str());
    TEST_ASSERT_EQUAL_STRING(BASE.c_str(), s.base_topic.c_str());
    MqttSettings ok = sanitize(valid(), BASE);
    TEST_ASSERT_EQUAL_STRING("192.168.1.10", ok.host.c_str());
    TEST_ASSERT_EQUAL_STRING("secret", ok.password.c_str());
}

// The default base topic is not stored: it follows the device id (key absent = default)
void test_stored_base_topic_omits_the_default(void) {
    TEST_ASSERT_EQUAL_STRING("", storedBaseTopic(BASE, BASE).c_str());
    TEST_ASSERT_EQUAL_STRING("", storedBaseTopic("", BASE).c_str());
    TEST_ASSERT_EQUAL_STRING("home/ups", storedBaseTopic("home/ups", BASE).c_str());
}

// --- topics ---

void test_topics(void) {
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3", mqttDefaultBaseTopic("ESP32-S3-A1B2C3").c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/log", mqttLogTopic(BASE).c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/availability", mqttAvailabilityTopic(BASE).c_str());
}

// --- notice of a change ---

void test_change_line_lists_the_changes_without_the_password(void) {
    MqttSettings a = valid();
    MqttSettings b = valid();
    b.host = "mqtt.lan";
    b.port = 1884;
    b.base_topic = "home/ups";
    b.username = "other";
    b.password = "new-secret";
    String line = mqttBrokerChangeLine(a, b, "admin");
    TEST_ASSERT_EQUAL_STRING(
        "[MQTT] Broker settings changed by 'admin': host 192.168.1.10 -> mqtt.lan, port 1883 -> 1884, "
        "base topic esp32-nut/ESP32-S3-A1B2C3 -> home/ups, username changed, password changed",
        line.c_str());
    TEST_ASSERT_TRUE(line.indexOf("secret") < 0);
}

void test_change_line_first_configuration(void) {
    MqttSettings a = mqttDefaults(BASE);
    MqttSettings b = valid();
    TEST_ASSERT_EQUAL_STRING(
        "[MQTT] Broker settings changed by 'admin': host (none) -> 192.168.1.10, username changed, password changed",
        mqttBrokerChangeLine(a, b, "admin").c_str());
}

void test_change_line_empty_when_nothing_changed(void) {
    TEST_ASSERT_EQUAL_STRING("", mqttBrokerChangeLine(valid(), valid(), "admin").c_str());
}

// --- run rule ---

void test_run_rule_starts_only_with_broker_use_and_network(void) {
    // configured, uses, network_up, running, settings_changed
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, false, false) == MqttRunAction::Start);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, false, true) == MqttRunAction::Start);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, false, false, false) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(true, 0, true, false, false) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(false, MQTT_USE_LOG, true, false, false) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(false, 0, false, false, true) == MqttRunAction::None);
}

void test_run_rule_stops_without_uses_or_broker(void) {
    TEST_ASSERT_TRUE(decideMqttRun(true, 0, true, true, false) == MqttRunAction::Stop);
    TEST_ASSERT_TRUE(decideMqttRun(true, 0, false, true, true) == MqttRunAction::Stop);
    TEST_ASSERT_TRUE(decideMqttRun(false, MQTT_USE_LOG, true, true, true) == MqttRunAction::Stop);
}

void test_run_rule_keeps_the_client_when_the_network_drops(void) {
    // esp-mqtt reconnects by itself once the link is back
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, false, true, false) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, true, false) == MqttRunAction::None);
}

void test_run_rule_restarts_on_a_change(void) {
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, true, true) == MqttRunAction::Restart);
    // Without network the new client would wait anyway: stop now, start when the link is up
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, false, true, true) == MqttRunAction::Stop);
}

void test_run_rule_stops_before_a_restart(void) {
    // A restart is a wanted disconnection: offline, then stop, whatever the uses say
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, true, false, true) == MqttRunAction::Stop);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, true, true, true) == MqttRunAction::Stop);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, false, true, false, true) == MqttRunAction::Stop);
}

void test_run_rule_never_starts_once_a_restart_is_announced(void) {
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, false, false, true) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(true, MQTT_USE_LOG, true, false, true, true) == MqttRunAction::None);
}

void test_effective_uses_add_the_discovery_while_a_removal_is_queued(void) {
    TEST_ASSERT_EQUAL(0, mqttEffectiveUses(0, false));
    TEST_ASSERT_EQUAL(MQTT_USE_DISCOVERY, mqttEffectiveUses(0, true));
    TEST_ASSERT_EQUAL(MQTT_USE_LOG | MQTT_USE_DISCOVERY, mqttEffectiveUses(MQTT_USE_LOG, true));
    TEST_ASSERT_EQUAL(MQTT_USE_STATE, mqttEffectiveUses(MQTT_USE_STATE, false));
}

void test_run_rule_after_giving_up_the_removals(void) {
    // US-174: the client runs, the removal queue was just emptied
    // configured, uses, network_up, running, settings_changed
    TEST_ASSERT_TRUE(decideMqttRun(true, mqttEffectiveUses(0, false), true, true, false) == MqttRunAction::Stop);
    TEST_ASSERT_TRUE(decideMqttRun(true, mqttEffectiveUses(0, false), false, true, false) == MqttRunAction::Stop);
    // Another use keeps it running
    TEST_ASSERT_TRUE(decideMqttRun(true, mqttEffectiveUses(MQTT_USE_LOG, false), true, true, false) == MqttRunAction::None);
    TEST_ASSERT_TRUE(decideMqttRun(true, mqttEffectiveUses(MQTT_USE_STATE, false), true, true, false) == MqttRunAction::None);
    // Not given up: the removal keeps it running (US-170)
    TEST_ASSERT_TRUE(decideMqttRun(true, mqttEffectiveUses(0, true), true, true, false) == MqttRunAction::None);
}

void test_restart_waits_only_for_an_open_session(void) {
    // running, connected: without a session nobody hears offline, and esp-mqtt may sit in its
    // reconnect pause for seconds (field test: +2.6 s with the broker down)
    TEST_ASSERT_TRUE(mqttRestartNeedsWait(true, true));
    TEST_ASSERT_FALSE(mqttRestartNeedsWait(true, false));
    TEST_ASSERT_FALSE(mqttRestartNeedsWait(false, false));
}

// --- status ---

void test_idle_reasons(void) {
    TEST_ASSERT_TRUE(mqttIdleReason(true, 0, true) == MqttIdleReason::NothingToPublish);
    TEST_ASSERT_TRUE(mqttIdleReason(false, 0, false) == MqttIdleReason::NothingToPublish);
    TEST_ASSERT_TRUE(mqttIdleReason(false, MQTT_USE_LOG, true) == MqttIdleReason::NotConfigured);
    TEST_ASSERT_TRUE(mqttIdleReason(true, MQTT_USE_LOG, false) == MqttIdleReason::NotConnected);
    TEST_ASSERT_TRUE(mqttIdleReason(true, MQTT_USE_LOG, true) == MqttIdleReason::None);
}

void test_status_names(void) {
    TEST_ASSERT_EQUAL_STRING("idle", mqttStateName(MqttState::Idle));
    TEST_ASSERT_EQUAL_STRING("connecting", mqttStateName(MqttState::Connecting));
    TEST_ASSERT_EQUAL_STRING("connected", mqttStateName(MqttState::Connected));
    TEST_ASSERT_EQUAL_STRING("error", mqttStateName(MqttState::Error));
    TEST_ASSERT_EQUAL_STRING("", mqttIdleReasonName(MqttIdleReason::None));
    TEST_ASSERT_EQUAL_STRING("nothing_to_publish", mqttIdleReasonName(MqttIdleReason::NothingToPublish));
    TEST_ASSERT_EQUAL_STRING("not_configured", mqttIdleReasonName(MqttIdleReason::NotConfigured));
    TEST_ASSERT_EQUAL_STRING("not_connected", mqttIdleReasonName(MqttIdleReason::NotConnected));
}

// --- connection errors and lines ---

void test_connect_error_texts(void) {
    TEST_ASSERT_EQUAL_STRING("Connection refused: unacceptable protocol version", mqttConnectErrorText(1, 0, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Connection refused: identifier rejected", mqttConnectErrorText(2, 0, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Connection refused: server unavailable", mqttConnectErrorText(3, 0, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Connection refused: bad username or password", mqttConnectErrorText(4, 0, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Connection refused: not authorized", mqttConnectErrorText(5, 0, false).c_str());
    TEST_ASSERT_EQUAL_STRING("Broker unreachable (errno 104)", mqttConnectErrorText(0, 104, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Broker unreachable", mqttConnectErrorText(0, 0, true).c_str());
    TEST_ASSERT_EQUAL_STRING("Connection failed", mqttConnectErrorText(0, 0, false).c_str());
}

void test_conn_log_one_line_per_failure_period(void) {
    MqttConnLog log;
    log.reset("192.168.1.10:1883");
    TEST_ASSERT_EQUAL_STRING("[MQTT] Cannot connect to 192.168.1.10:1883: Broker unreachable (errno 113)",
                             log.onError("Broker unreachable (errno 113)", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 113)", false).c_str());
    // The retries fail with other errno values: still the same failure period
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 111)", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onError("Connection refused: bad username or password", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onLost().c_str());  // never connected: nothing lost
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connected to 192.168.1.10:1883", log.onConnected().c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onConnected().c_str());
}

void test_conn_log_lost_then_reason_then_back(void) {
    MqttConnLog log;
    log.reset("mqtt.lan:1883");
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connected to mqtt.lan:1883", log.onConnected().c_str());
    // esp-mqtt reports the transport error of a dropped session before the disconnection
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 104)", true).c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connection to mqtt.lan:1883 lost, reconnecting", log.onLost().c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onLost().c_str());
    // The failed reconnections belong to the same period: no "Cannot connect" line
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 111)", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 113)", false).c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connected to mqtt.lan:1883", log.onConnected().c_str());
    // A new period logs again
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connection to mqtt.lan:1883 lost, reconnecting", log.onLost().c_str());
}

// Whatever the order of the events of one outage, a single line until the session is back
void test_conn_log_error_polled_before_the_disconnection(void) {
    MqttConnLog log;
    log.reset("mqtt.lan:1883");
    log.onConnected();
    TEST_ASSERT_EQUAL_STRING("[MQTT] Connection to mqtt.lan:1883 lost, reconnecting", log.onLost().c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 104)", true).c_str());
    TEST_ASSERT_EQUAL_STRING("", log.onError("Broker unreachable (errno 111)", false).c_str());
}

// ---- UPS state (US-169): settings, topics, JSON of the variables, publish rule ----

void test_state_settings_defaults_and_interval(void) {
    MqttStateSettings d = mqttStateDefaults();
    TEST_ASSERT_FALSE(d.enabled);
    TEST_ASSERT_EQUAL(30, d.interval_s);
    TEST_ASSERT_FALSE(validStateInterval(9));
    TEST_ASSERT_TRUE(validStateInterval(10));
    TEST_ASSERT_TRUE(validStateInterval(3600));
    TEST_ASSERT_FALSE(validStateInterval(3601));
    TEST_ASSERT_FALSE(validStateInterval(0));
}

void test_state_settings_sanitize(void) {
    MqttStateSettings s = { true, 5 };
    s = sanitize(s);
    TEST_ASSERT_TRUE(s.enabled);  // kept: without a broker nothing starts
    TEST_ASSERT_EQUAL(30, s.interval_s);
    s = { false, 3601 };
    TEST_ASSERT_EQUAL(30, sanitize(s).interval_s);
    s = { true, 60 };
    TEST_ASSERT_EQUAL(60, sanitize(s).interval_s);
}

void test_state_change_line(void) {
    const MqttStateSettings off = { false, 30 };
    const MqttStateSettings on = { true, 30 };
    const MqttStateSettings on60 = { true, 60 };
    TEST_ASSERT_EQUAL_STRING("[MQTT] UPS state publishing enabled by 'admin': every 30 s",
                             mqttStateChangeLine(off, on, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] UPS state publishing disabled by 'admin'",
                             mqttStateChangeLine(on, off, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] UPS state interval changed by 'admin': 30 -> 60 s",
                             mqttStateChangeLine(on, on60, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("[MQTT] UPS state publishing enabled by 'admin': every 60 s",
                             mqttStateChangeLine(off, on60, "admin").c_str());
    TEST_ASSERT_EQUAL_STRING("", mqttStateChangeLine(on, on, "admin").c_str());
}

void test_state_topics(void) {
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/status", mqttStatusTopic(BASE).c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/state", mqttStateTopic(BASE).c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/ups_connected", mqttUpsConnectedTopic(BASE).c_str());
    TEST_ASSERT_NOT_EQUAL(MQTT_USE_LOG, MQTT_USE_STATE);
    TEST_ASSERT_EQUAL(0, MQTT_USE_LOG & MQTT_USE_STATE);
}

void test_json_number_grammar(void) {
    const char* numbers[] = { "0", "100", "13.6", "-5", "1e3", "2.5E-2", "-0.5" };
    for (const char* n : numbers) TEST_ASSERT_TRUE_MESSAGE(mqttJsonNumber(n), n);
    const char* texts[] = { "", "Eaton", "05", "1.", ".5", "-", "+1", "1e", "0x10", "1 ", " 1", "NaN", "inf", "1,5" };
    for (const char* t : texts) TEST_ASSERT_FALSE_MESSAGE(mqttJsonNumber(t), t);
}

static std::string stateJson(const std::vector<MqttStateValue>& vars, size_t cap = 1024) {
    std::vector<char> buf(cap);
    size_t n = formatMqttStateJson(vars.data(), vars.size(), buf.data(), cap);
    if (n == 0) return std::string("<none>");
    TEST_ASSERT_EQUAL(n, strlen(buf.data()));
    return std::string(buf.data(), n);
}

void test_state_json_types_and_order(void) {
    std::vector<MqttStateValue> vars = {
        { "battery.charge", "100", true },
        { "battery.voltage", "13.6", true },
        { "device.type", "ups", false },
        { "driver.flag.ignorelb", "enabled", true },  // NUMBER with text: a string
        { "ups.mfr", "EATON", false },
        { "ups.serial", "05", false },
        { "ups.status", "OL", false },
    };
    TEST_ASSERT_EQUAL_STRING(
        "{\"battery.charge\":100,\"battery.voltage\":13.6,\"device.type\":\"ups\","
        "\"driver.flag.ignorelb\":\"enabled\",\"ups.mfr\":\"EATON\",\"ups.serial\":\"05\",\"ups.status\":\"OL\"}",
        stateJson(vars).c_str());
}

void test_state_json_escapes_and_exclusions(void) {
    std::vector<MqttStateValue> vars = {
        { "ups.model", "Eaton \"3S\" \\ 700", false },
        { "ups.status.on_battery", "1", true },
        { "ups.text", "a\tb\x01", false },
    };
    TEST_ASSERT_EQUAL_STRING("{\"ups.model\":\"Eaton \\\"3S\\\" \\\\ 700\",\"ups.text\":\"a\\tb\\u0001\"}",
                             stateJson(vars).c_str());
    std::vector<MqttStateValue> none;
    TEST_ASSERT_EQUAL_STRING("{}", stateJson(none).c_str());
}

void test_state_json_never_truncated(void) {
    std::vector<MqttStateValue> vars = { { "battery.charge", "100", true }, { "ups.status", "OL", false } };
    const std::string full = stateJson(vars);
    // Exactly the room it needs (with the terminator), then one byte less
    TEST_ASSERT_EQUAL_STRING(full.c_str(), stateJson(vars, full.size() + 1).c_str());
    TEST_ASSERT_EQUAL_STRING("<none>", stateJson(vars, full.size()).c_str());
    TEST_ASSERT_EQUAL_STRING("<none>", stateJson(vars, 5).c_str());
    char tiny[1] = { 'x' };
    TEST_ASSERT_EQUAL(0, (int)formatMqttStateJson(vars.data(), vars.size(), tiny, 1));
    TEST_ASSERT_EQUAL('\0', tiny[0]);
}

static void assertPublish(MqttStatePublish p, bool ups_connected, bool values) {
    TEST_ASSERT_EQUAL(ups_connected, p.ups_connected);
    TEST_ASSERT_EQUAL(values, p.values);
}

void test_state_plan_first_round_publishes_everything(void) {
    MqttStatePlanner plan;
    assertPublish(plan.next(true, "OL", 1000, 30000), true, true);
    MqttStatePlanner lost;
    assertPublish(lost.next(false, "", 1000, 30000), true, false);  // only ups_connected false
}

void test_state_plan_interval_and_status_change(void) {
    MqttStatePlanner plan;
    plan.next(true, "OL", 1000, 30000);
    assertPublish(plan.next(true, "OL", 30999, 30000), false, false);
    assertPublish(plan.next(true, "OL", 31000, 30000), false, true);
    // A change of ups.status goes out at once, and the interval starts again from there
    assertPublish(plan.next(true, "OB DISCHRG", 32000, 30000), false, true);
    assertPublish(plan.next(true, "OB DISCHRG", 61999, 30000), false, false);
    assertPublish(plan.next(true, "OB DISCHRG", 62000, 30000), false, true);
}

void test_state_plan_ups_lost_and_found(void) {
    MqttStatePlanner plan;
    plan.next(true, "OL", 1000, 30000);
    assertPublish(plan.next(false, "", 2000, 30000), true, false);
    // While it is missing nothing at all, the interval included
    assertPublish(plan.next(false, "", 40000, 30000), false, false);
    assertPublish(plan.next(false, "", 90000, 30000), false, false);
    // Back: ups_connected true and the values at once
    assertPublish(plan.next(true, "OL", 91000, 30000), true, true);
    assertPublish(plan.next(true, "OL", 92000, 30000), false, false);
}

void test_state_plan_reset_and_millis_wrap(void) {
    MqttStatePlanner plan;
    plan.next(true, "OL", 0xFFFFF000u, 30000);
    assertPublish(plan.next(true, "OL", 0xFFFFF000u + 29999u, 30000), false, false);
    assertPublish(plan.next(true, "OL", 0xFFFFF000u + 30000u, 30000), false, true);  // wrapped
    plan.reset();
    assertPublish(plan.next(true, "OL", 100, 30000), true, true);
}

// ---- Retained slots (US-169): the last payload of each UPS state topic ----

static bool due(const MqttRetainedSlots& slots, uint32_t now, MqttSlot expected) {
    MqttSlot slot;
    uint32_t gen;
    return slots.nextDue(now, slot, gen) && slot == expected;
}

static bool noneDue(const MqttRetainedSlots& slots, uint32_t now) {
    MqttSlot slot;
    uint32_t gen;
    return !slots.nextDue(now, slot, gen);
}

static void sendNext(MqttRetainedSlots& slots, uint32_t now) {
    MqttSlot slot;
    uint32_t gen;
    TEST_ASSERT_TRUE(slots.nextDue(now, slot, gen));
    slots.sent(slot, gen);
}

void test_slots_post_then_send_in_order(void) {
    MqttRetainedSlots slots;
    TEST_ASSERT_TRUE(noneDue(slots, 0));
    slots.post(MqttSlot::State, "{}");
    slots.post(MqttSlot::Status, "OL");
    slots.post(MqttSlot::UpsConnected, "true");
    // ups_connected first, then status, then state
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::UpsConnected));
    TEST_ASSERT_EQUAL_STRING("true", slots.payload(MqttSlot::UpsConnected).c_str());
    sendNext(slots, 0);
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::Status));
    sendNext(slots, 0);
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::State));
    sendNext(slots, 0);
    TEST_ASSERT_TRUE(noneDue(slots, 0));
}

void test_slots_newer_payload_survives_an_older_send(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::Status, "OL");
    MqttSlot slot;
    uint32_t gen;
    TEST_ASSERT_TRUE(slots.nextDue(0, slot, gen));
    // A new value arrives while the old one is being sent: it is still due afterwards
    slots.post(MqttSlot::Status, "OB DISCHRG");
    slots.sent(slot, gen);
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::Status));
    TEST_ASSERT_EQUAL_STRING("OB DISCHRG", slots.payload(MqttSlot::Status).c_str());
}

// Review: a send in flight across clear() + post() must not mark the new payload as sent
// (ups_connected false would stay unsent while the broker keeps true)
void test_slots_send_in_flight_across_clear(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::UpsConnected, "true");
    MqttSlot slot;
    uint32_t gen;
    TEST_ASSERT_TRUE(slots.nextDue(0, slot, gen));
    slots.clear();
    slots.post(MqttSlot::UpsConnected, "false");
    slots.sent(slot, gen);
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::UpsConnected));
    TEST_ASSERT_EQUAL_STRING("false", slots.payload(MqttSlot::UpsConnected).c_str());
}

// Review: a state JSON too large drops the previous one, not sent again after a reconnection
// next to a newer status
void test_slots_drop_one(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::Status, "OL");
    slots.post(MqttSlot::State, "{\"ups.status\":\"OL\"}");
    MqttSlot slot;
    uint32_t gen;
    while (slots.nextDue(0, slot, gen)) slots.sent(slot, gen);
    slots.post(MqttSlot::State, "{\"ups.status\":\"OL\",\"x\":1}");
    TEST_ASSERT_TRUE(slots.nextDue(0, slot, gen));
    TEST_ASSERT_TRUE(slot == MqttSlot::State);
    slots.drop(MqttSlot::State);
    slots.sent(slot, gen);  // the send in flight before the drop
    TEST_ASSERT_TRUE(noneDue(slots, 0));
    TEST_ASSERT_EQUAL_STRING("", slots.payload(MqttSlot::State).c_str());
    slots.reconnected();
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::Status));
    slots.nextDue(0, slot, gen);
    slots.sent(slot, gen);
    TEST_ASSERT_TRUE(noneDue(slots, 0));
}

void test_slots_refused_waits_a_second(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::State, "{}");
    MqttSlot slot;
    uint32_t gen;
    TEST_ASSERT_TRUE(slots.nextDue(5000, slot, gen));
    slots.refused(slot, 5000);
    TEST_ASSERT_TRUE(noneDue(slots, 5999));
    TEST_ASSERT_TRUE(due(slots, 6000, MqttSlot::State));
    // A new payload goes out at once
    slots.refused(MqttSlot::State, 6000);
    slots.post(MqttSlot::State, "{\"a\":1}");
    TEST_ASSERT_TRUE(due(slots, 6001, MqttSlot::State));
}

void test_slots_reconnected_sends_everything_again(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::UpsConnected, "true");
    slots.post(MqttSlot::Status, "OL");
    sendNext(slots, 0);
    sendNext(slots, 0);
    TEST_ASSERT_TRUE(noneDue(slots, 0));
    slots.reconnected();
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::UpsConnected));
    sendNext(slots, 0);
    TEST_ASSERT_TRUE(due(slots, 0, MqttSlot::Status));
    sendNext(slots, 0);
    // state never had a payload: nothing to send again
    TEST_ASSERT_TRUE(noneDue(slots, 0));
}

void test_slots_clear(void) {
    MqttRetainedSlots slots;
    slots.post(MqttSlot::Status, "OL");
    slots.clear();
    TEST_ASSERT_TRUE(noneDue(slots, 0));
    slots.reconnected();
    TEST_ASSERT_TRUE(noneDue(slots, 0));
    TEST_ASSERT_EQUAL_STRING("", slots.payload(MqttSlot::Status).c_str());
}

void test_slot_topics_and_qos(void) {
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/ups_connected", mqttSlotTopic(BASE, MqttSlot::UpsConnected).c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/status", mqttSlotTopic(BASE, MqttSlot::Status).c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut/ESP32-S3-A1B2C3/state", mqttSlotTopic(BASE, MqttSlot::State).c_str());
    TEST_ASSERT_EQUAL(1, mqttSlotQos(MqttSlot::UpsConnected));
    TEST_ASSERT_EQUAL(1, mqttSlotQos(MqttSlot::Status));
    TEST_ASSERT_EQUAL(0, mqttSlotQos(MqttSlot::State));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_slots_post_then_send_in_order);
    RUN_TEST(test_slots_newer_payload_survives_an_older_send);
    RUN_TEST(test_slots_send_in_flight_across_clear);
    RUN_TEST(test_slots_drop_one);
    RUN_TEST(test_slots_refused_waits_a_second);
    RUN_TEST(test_slots_reconnected_sends_everything_again);
    RUN_TEST(test_slots_clear);
    RUN_TEST(test_slot_topics_and_qos);
    RUN_TEST(test_state_settings_defaults_and_interval);
    RUN_TEST(test_state_settings_sanitize);
    RUN_TEST(test_state_change_line);
    RUN_TEST(test_state_topics);
    RUN_TEST(test_json_number_grammar);
    RUN_TEST(test_state_json_types_and_order);
    RUN_TEST(test_state_json_escapes_and_exclusions);
    RUN_TEST(test_state_json_never_truncated);
    RUN_TEST(test_state_plan_first_round_publishes_everything);
    RUN_TEST(test_state_plan_interval_and_status_change);
    RUN_TEST(test_state_plan_ups_lost_and_found);
    RUN_TEST(test_state_plan_reset_and_millis_wrap);
    RUN_TEST(test_run_rule_starts_only_with_broker_use_and_network);
    RUN_TEST(test_run_rule_stops_without_uses_or_broker);
    RUN_TEST(test_run_rule_keeps_the_client_when_the_network_drops);
    RUN_TEST(test_run_rule_restarts_on_a_change);
    RUN_TEST(test_run_rule_stops_before_a_restart);
    RUN_TEST(test_run_rule_never_starts_once_a_restart_is_announced);
    RUN_TEST(test_effective_uses_add_the_discovery_while_a_removal_is_queued);
    RUN_TEST(test_run_rule_after_giving_up_the_removals);
    RUN_TEST(test_restart_waits_only_for_an_open_session);
    RUN_TEST(test_idle_reasons);
    RUN_TEST(test_status_names);
    RUN_TEST(test_connect_error_texts);
    RUN_TEST(test_conn_log_one_line_per_failure_period);
    RUN_TEST(test_conn_log_lost_then_reason_then_back);
    RUN_TEST(test_conn_log_error_polled_before_the_disconnection);
    RUN_TEST(test_defaults);
    RUN_TEST(test_valid_settings);
    RUN_TEST(test_host_is_required_and_checked);
    RUN_TEST(test_port_zero_is_refused);
    RUN_TEST(test_base_topic_rules);
    RUN_TEST(test_credentials_length);
    RUN_TEST(test_error_texts_and_fields);
    RUN_TEST(test_sanitize_corrupted_values);
    RUN_TEST(test_stored_base_topic_omits_the_default);
    RUN_TEST(test_topics);
    RUN_TEST(test_change_line_lists_the_changes_without_the_password);
    RUN_TEST(test_change_line_first_configuration);
    RUN_TEST(test_change_line_empty_when_nothing_changed);
    return UNITY_END();
}
