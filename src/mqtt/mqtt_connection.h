#ifndef MQTT_CONNECTION_H
#define MQTT_CONNECTION_H

#include <Arduino.h>
#include <atomic>
#include <memory>
#include <mutex>
#include "mqtt_client.h"
#include "MqttSettings.h"
#include "MqttStatus.h"
#include "MqttConnLog.h"
#include "MqttRetainedSlots.h"
#include "MqttDiscoveryQueue.h"

class AppNetworkManager;

/**
 * @brief Connection to the MQTT broker of the MQTT tab (US-168, issue #69). Adapter of the
 * mqtt module (ADR 0010): the only code that calls esp-mqtt. Shared by the uses that publish
 * (the System Log, the UPS state of US-169 and the Home Assistant discovery of US-170); the
 * decisions are in MqttCore (native tests).
 *
 * Tasks. configure(), status(), setUse(), post(), clearSlots(), postDiscovery() and
 * abandonDiscoveryCleanup() may be called from any
 * task, the web server and the UPS state publisher (loopTask) included: they only store
 * values under a mutex or in atomics. poll(), publish() and publishNow() belong to one
 * owner task, the log task in this version, because starting, stopping and reconfiguring
 * the client can block for seconds (esp_mqtt_client_stop() waits for the MQTT task): never
 * from the loopTask. The esp-mqtt event handler runs in the MQTT task and only sets atomic
 * flags; poll() turns them into the status and the [MQTT] lines (one per failure period).
 * announceRestart() is for the task that restarts the board (loopTask): it calls no esp-mqtt
 * function, it asks the owner task to stop the client and waits for it, within a limit.
 *
 * Plain MQTT 3.1.1 over TCP, no TLS. Last Will "offline" retained on <base>/availability,
 * "online" retained once connected, "offline" before a wanted disconnection (turning the
 * last use off, or a restart of the board). The client
 * exists only while a use is on (MqttRunRule.h): with every use off there is no MQTT task.
 * Same code for Wi-Fi and Ethernet, on every board; never in AP mode.
 */
class MqttConnection {
public:
    void begin(const AppNetworkManager* network);

    // Any task: applied by the next poll() of the owner task. An empty base topic means the
    // default, esp32-nut/<device id>, resolved when the client starts
    void configure(const MqttSettings& settings);
    // Any task: copy for the Web UI
    MqttStatus status() const;
    // The task about to restart the board, right before the restart: the owner task publishes
    // offline and stops the client, and it does not start again. Waits at most wait_ms, and
    // only while the broker holds a session (MqttRunRule.h). true when nothing was left to wait for
    bool announceRestart(uint32_t wait_ms);

    // Any task: a use switched on or off; the owner task starts or stops the client in poll()
    void setUse(uint8_t use, bool on);
    // Any task: the last payload of a UPS state topic, sent retained by the owner task once
    // connected, and again after every reconnection (MqttRetainedSlots.h)
    void post(MqttSlot slot, const String& payload);
    // Any task: the UPS was lost, or the use was switched off
    void clearSlots();
    // Any task: one topic has nothing left to send, not even after a reconnection
    void dropSlot(MqttSlot slot);
    // Any task: the use was switched off; "last published" starts again from never
    void forgetStatePublished();
    // Any task: what the Home Assistant discovery wants on the broker (MqttDiscoveryQueue.h).
    // The owner task builds each config when it sends it, from device and the base topic in
    // use, and keeps the client running until the removals have gone out
    void postDiscovery(const MqttDiscoveryTarget& target, const MqttDiscoveryDevice& device);
    // Any task: removals of Home Assistant entities still to send (the owner task must run)
    bool discoveryCleanupPending() const { return _ha_cleanup.load(); }
    // Any task (US-174): the user gives up the removals still to send, the broker being
    // unreachable. The owner task stops the client in its next poll() unless another use is on.
    // true when a removal was queued
    bool abandonDiscoveryCleanup();

    // Owner task
    void poll(uint32_t now);
    // The broker accepted the session (any task)
    bool connected() const { return _connected.load(); }
    // QoS 0 through the esp-mqtt outbox, sent by the MQTT task: never waits for the broker.
    // false when not connected or the outbox is full (counted in "failed")
    bool publish(const char* topic, const char* payload, size_t len);
    // QoS 0 sent now from the owner task, for the last messages before a disconnection
    bool publishNow(const char* topic, const char* payload, size_t len, bool retain);
    // The client runs, should run (a use is on and the broker is set: it waits for the
    // network) or new settings wait: the owner task must keep calling poll()
    bool needsPoll() const;
    // <base>/log of the settings in use
    String logTopic() const;

private:
    static void onEvent(void* arg, esp_event_base_t base, int32_t id, void* data);
    bool networkUp() const;
    void start(uint32_t now);
    void stop();
    void handleEvents();
    // Owner task, connected: the retained slots that are due
    void sendSlots(uint32_t now);
    // Owner task, connected: at most one discovery config or removal
    void sendDiscovery(uint32_t now);
    // The uses switched on, plus the discovery while a removal is due
    uint8_t uses() const;
    // Owner task: the state for the Web UI, with its detail
    void setState(MqttState state, const String& error);

    const AppNetworkManager* _network = nullptr;

    // Written by configure(), read by poll() and status(): guarded by _mutex
    mutable std::mutex _mutex;
    MqttSettings _latest;
    bool _has_pending = false;
    MqttStatus _status;

    // UPS state payloads: posted by the publisher, sent by the owner task. Their own mutex,
    // never held across an esp-mqtt call
    mutable std::mutex _slot_mutex;
    MqttRetainedSlots _slots;
    // Home Assistant discovery (US-170), under _slot_mutex too
    MqttDiscoveryQueue _discovery;
    MqttDiscoveryDevice _ha_device;

    // Owner task. The strings handed to esp-mqtt live as long as the client
    MqttSettings _active;
    String _client_id;
    String _broker;
    String _base_topic;
    String _availability_topic;
    esp_mqtt_client_handle_t _client = nullptr;
    MqttConnLog _log;
    MqttState _state = MqttState::Idle;
    uint32_t _published = 0;
    uint32_t _failed = 0;
    uint32_t _state_published_ms = 0;
    uint32_t _next_start = 0;
    bool _start_failed = false;
    uint32_t _seen_connects = 0;
    uint32_t _seen_disconnects = 0;
    uint32_t _seen_errors = 0;
    // Config being sent: allocated while the discovery has something to send
    std::unique_ptr<char[]> _ha_json;
    bool _ha_problem_logged = false;

    // Shared with status() and the MQTT task
    std::atomic<uint8_t> _uses{0};
    // A discovery removal is due (MqttDiscoveryQueue::cleanupPending())
    std::atomic<bool> _ha_cleanup{false};
    std::atomic<bool> _running{false};
    // Set by announceRestart(), never cleared: the board restarts
    std::atomic<bool> _restarting{false};
    std::atomic<bool> _connected{false};
    std::atomic<uint32_t> _connects{0};
    std::atomic<uint32_t> _disconnects{0};
    std::atomic<uint32_t> _errors{0};
    std::atomic<int> _error_connack{0};
    std::atomic<int> _error_errno{0};
    std::atomic<bool> _error_tcp{false};
    std::atomic<bool> _error_session_up{false};
};

#endif  // MQTT_CONNECTION_H
