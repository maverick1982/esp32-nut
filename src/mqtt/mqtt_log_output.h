#ifndef MQTT_LOG_OUTPUT_H
#define MQTT_LOG_OUTPUT_H

#include <Arduino.h>
#include <mutex>
#include "LogOutput.h"
#include "MqttLogSettings.h"

class MqttConnection;
class NtpClock;

/**
 * @brief MQTT output of Remote logging (US-168, issue #69): the second output of the log
 * fanout (ADR 0012), in the mqtt module. Each line goes to <base>/log as JSON
 * {id, time, level, msg[, board_time]} (LogRecordJson.h), QoS 0, not retained.
 *
 * Runs in the log task, which also owns the MQTT client (MqttConnection::poll()): delivery
 * only hands the line to the esp-mqtt outbox, never waits for the broker. configure() may
 * be called from the web server: the settings wait under a mutex and poll() applies them.
 * Its own lines start with tag() "[MQTT]": they stay in the System Log and go to syslog,
 * not to MQTT.
 */
class MqttLogOutput : public ILogOutput {
public:
    void begin(MqttConnection* connection, const NtpClock* clock);
    // who: the Web UI user who changed the settings, empty for the saved ones at boot
    void configure(const MqttLogSettings& settings, const String& who = String());
    // Copy of the line counters for the Web UI, refreshed by poll()
    LogOutputStats statsCopy() const;

    const char* name() const override { return "mqtt"; }
    const char* tag() const override { return "[MQTT]"; }
    bool enabled() const override { return _active.enabled; }
    // Enabled, new settings not applied yet, or a client still to stop or reconfigure: the
    // log task stays alive until the MQTT client is gone (US-151)
    bool wanted() const override;
    void poll(uint32_t now) override;
    bool ready() const override;
    bool deliver(const LogRecord& record) override;

private:
    void apply(const MqttLogSettings& s, const String& who);
    // A line straight to the log topic, outside the queue (before the output is turned off)
    void publishNow(const char* msg);
    // ISO 8601 board time of a line written at uptime_ms; false without the network time
    bool boardTime(uint32_t uptime_ms, char* out, size_t len) const;

    MqttConnection* _connection = nullptr;
    const NtpClock* _clock = nullptr;

    // Written by configure(), read by poll(); copy of the stats: guarded by _mutex
    mutable std::mutex _mutex;
    MqttLogSettings _pending = mqttLogDefaults();
    String _pending_who;
    bool _has_pending = false;
    LogOutputStats _stats_copy = { 0, 0, 0, 0 };

    // Log task only
    MqttLogSettings _active = mqttLogDefaults();
};

#endif  // MQTT_LOG_OUTPUT_H
