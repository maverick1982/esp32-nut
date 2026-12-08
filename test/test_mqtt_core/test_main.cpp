#include <unity.h>
#include <string>
#include "MqttSettings.h"
#include "MqttTopics.h"
#include "MqttSettingsChange.h"
#include "MqttRunRule.h"
#include "MqttStatus.h"
#include "MqttConnLog.h"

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

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_run_rule_starts_only_with_broker_use_and_network);
    RUN_TEST(test_run_rule_stops_without_uses_or_broker);
    RUN_TEST(test_run_rule_keeps_the_client_when_the_network_drops);
    RUN_TEST(test_run_rule_restarts_on_a_change);
    RUN_TEST(test_run_rule_stops_before_a_restart);
    RUN_TEST(test_run_rule_never_starts_once_a_restart_is_announced);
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
