#include "mqtt/mqtt_connection.h"
#include "network/network_manager.h"
#include "core/app_logger.h"
#include "MqttRunRule.h"
#include "MqttTopics.h"
#include "MqttStateJson.h"
#include "MqttDiscoveryJson.h"
#include <new>

static const char* kOnline = "online";
static const char* kOffline = "offline";
// After a client that could not be created (no memory): try again later, not at every poll
static const uint32_t START_RETRY_MS = 30UL * 1000UL;

void MqttConnection::begin(const AppNetworkManager* network) {
    _network = network;
    std::lock_guard<std::mutex> lock(_mutex);
    _status.state = MqttState::Idle;
    _status.idle_reason = MqttIdleReason::NothingToPublish;
    _status.published = 0;
    _status.failed = 0;
    _status.uses = 0;
    _status.state_published_ms = 0;
    _status.ha_entities = 0;
    _status.ha_cleanup_pending = false;
}

void MqttConnection::configure(const MqttSettings& settings) {
    std::lock_guard<std::mutex> lock(_mutex);
    _latest = settings;
    _has_pending = true;
    _status.broker = mqttConfigured(settings) ? settings.host + ":" + String(settings.port) : String("");
}

MqttStatus MqttConnection::status() const {
    MqttStatus s;
    bool configured;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        s = _status;
        configured = mqttConfigured(_latest);
    }
    s.uses = uses();
    s.ha_cleanup_pending = _ha_cleanup.load();
    s.client_id = _network ? _network->deviceId() : String("");
    if (_running.load()) {
        s.idle_reason = MqttIdleReason::None;
        return s;
    }
    s.idle_reason = mqttIdleReason(configured, s.uses, networkUp());
    // A client that should run but could not start (no memory) keeps its Error state
    if (s.idle_reason == MqttIdleReason::None && s.state == MqttState::Error) return s;
    s.state = MqttState::Idle;
    s.error = "";
    return s;
}

bool MqttConnection::networkUp() const {
    return _network && _network->isConnected() && !_network->isApMode();
}

void MqttConnection::setUse(uint8_t use, bool on) {
    // One atomic step: the log task and the loopTask switch their own bit
    if (on) {
        _uses.fetch_or(use);
    } else {
        _uses.fetch_and((uint8_t)~use);
    }
}

void MqttConnection::post(MqttSlot slot, const String& payload) {
    std::lock_guard<std::mutex> lock(_slot_mutex);
    _slots.post(slot, payload);
}

void MqttConnection::clearSlots() {
    std::lock_guard<std::mutex> lock(_slot_mutex);
    _slots.clear();
}

void MqttConnection::dropSlot(MqttSlot slot) {
    std::lock_guard<std::mutex> lock(_slot_mutex);
    _slots.drop(slot);
}

void MqttConnection::forgetStatePublished() {
    // Also in the status, for when the owner task no longer polls (client stopped). Lock
    // order _slot_mutex then _mutex, as in poll()
    std::lock_guard<std::mutex> slot_lock(_slot_mutex);
    _state_published_ms = 0;
    std::lock_guard<std::mutex> lock(_mutex);
    _status.state_published_ms = 0;
}

uint8_t MqttConnection::uses() const {
    return mqttEffectiveUses(_uses.load(), _ha_cleanup.load());
}

void MqttConnection::postDiscovery(const MqttDiscoveryTarget& target, const MqttDiscoveryDevice& device) {
    std::lock_guard<std::mutex> lock(_slot_mutex);
    _ha_device = device;
    _discovery.want(target);
    _ha_cleanup.store(_discovery.cleanupPending());
}

bool MqttConnection::abandonDiscoveryCleanup() {
    // No esp-mqtt call: poll() sees the uses drop and stops the client (MqttRunRule.h)
    std::lock_guard<std::mutex> lock(_slot_mutex);
    const bool had = _discovery.abandonRemovals();
    _ha_cleanup.store(_discovery.cleanupPending());
    return had;
}

void MqttConnection::sendDiscovery(uint32_t now) {
    MqttDiscoveryItem item;
    MqttDiscoveryDevice device;
    {
        std::lock_guard<std::mutex> lock(_slot_mutex);
        if (!_discovery.nextDue(now, item)) {
            _ha_json.reset();
            return;
        }
        if (!item.remove) device = _ha_device;
    }
    const String topic = mqttDiscoveryTopic(item.prefix, item.entity, _client_id);
    const char* payload = "";
    size_t len = 0;
    if (!item.remove) {
        if (!_ha_json) _ha_json.reset(new (std::nothrow) char[MQTT_DISCOVERY_JSON_MAX]);
        if (_ha_json) len = formatDiscoveryConfig(device, _base_topic, item.entity, _ha_json.get(), MQTT_DISCOVERY_JSON_MAX);
        if (len == 0) {
            // No memory, or a config larger than measured: one line, then again in a second
            if (!_ha_problem_logged) {
                _ha_problem_logged = true;
                AppLogger::log("WARN", "[MQTT] Home Assistant config not published: %s", topic.c_str());
            }
            std::lock_guard<std::mutex> lock(_slot_mutex);
            _discovery.refused(item, now);
            return;
        }
        _ha_problem_logged = false;
        payload = _ha_json.get();
    }
    // Outside the mutex, like the slots. An empty retained payload removes the entity
    const bool ok = esp_mqtt_client_enqueue(_client, topic.c_str(), payload, (int)len, 1, 1, true) >= 0;
    std::lock_guard<std::mutex> lock(_slot_mutex);
    if (ok) {
        _discovery.sent(item);
        _published++;
    } else {
        _discovery.refused(item, now);
        _failed++;
    }
    _ha_cleanup.store(_discovery.cleanupPending());
}

void MqttConnection::sendSlots(uint32_t now) {
    MqttSlot slot;
    uint32_t gen;
    String payload;
    // At most one message per slot in a poll
    for (uint8_t i = 0; i < MQTT_SLOT_COUNT; i++) {
        {
            std::lock_guard<std::mutex> lock(_slot_mutex);
            if (!_slots.nextDue(now, slot, gen)) return;
            payload = _slots.payload(slot);
        }
        // Outside the mutex: the publisher (loopTask) never waits for esp-mqtt
        const String topic = mqttSlotTopic(_base_topic, slot);
        const bool ok = esp_mqtt_client_enqueue(_client, topic.c_str(), payload.c_str(), (int)payload.length(),
                                                mqttSlotQos(slot), 1, true) >= 0;
        std::lock_guard<std::mutex> lock(_slot_mutex);
        if (ok) {
            _slots.sent(slot, gen);
            _published++;
            if (slot == MqttSlot::State) _state_published_ms = now != 0 ? now : 1;
        } else {
            _slots.refused(slot, now);
            _failed++;
        }
    }
}

bool MqttConnection::announceRestart(uint32_t wait_ms) {
    // Raised first: a client about to start (a use just turned on) does not start any more
    _restarting.store(true);
    if (!mqttRestartNeedsWait(_running.load(), _connected.load())) return true;
    // The owner task (log_out) reaches poll() at least once a second: the rule says Stop
    const uint32_t start = millis();
    while (_running.load()) {
        if (millis() - start >= wait_ms) return false;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return true;
}

bool MqttConnection::needsPoll() const {
    if (_client) return true;
    const bool used = uses() != 0;
    std::lock_guard<std::mutex> lock(_mutex);
    // A use waiting for the network keeps the owner task alive (US-169: the UPS state may be
    // the only use, with no log output to keep it; US-170: so may a discovery removal)
    return _has_pending || (used && mqttConfigured(_latest));
}

String MqttConnection::logTopic() const {
    return mqttLogTopic(_base_topic);
}

void MqttConnection::setState(MqttState state, const String& error) {
    _state = state;
    std::lock_guard<std::mutex> lock(_mutex);
    _status.state = state;
    _status.error = error;
}

void MqttConnection::poll(uint32_t now) {
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (_has_pending) {
            _active = _latest;
            _has_pending = false;
            changed = true;
        }
    }
    if (changed) _start_failed = false;
    MqttRunAction action = decideMqttRun(mqttConfigured(_active), uses(), networkUp(), _client != nullptr, changed,
                                         _restarting.load());
    switch (action) {
    case MqttRunAction::Start:
        // A client that could not be created is tried again after a pause
        if (!_start_failed || (int32_t)(now - _next_start) >= 0) start(now);
        break;
    case MqttRunAction::Stop:
        stop();
        break;
    case MqttRunAction::Restart:
        stop();
        start(now);
        break;
    default:
        break;
    }
    if (_client) handleEvents();
    if (_client && _connected.load()) {
        sendSlots(now);
        sendDiscovery(now);
    }
    std::lock_guard<std::mutex> slot_lock(_slot_mutex);
    std::lock_guard<std::mutex> lock(_mutex);
    _status.published = _published;
    _status.failed = _failed;
    _status.state_published_ms = _state_published_ms;
    _status.ha_entities = _discovery.published();
}

void MqttConnection::start(uint32_t now) {
    _client_id = _network->deviceId();
    _broker = _active.host + ":" + String(_active.port);
    _base_topic = _active.base_topic.length() > 0 ? _active.base_topic : mqttDefaultBaseTopic(_client_id);
    _availability_topic = mqttAvailabilityTopic(_base_topic);

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.hostname = _active.host.c_str();
    cfg.broker.address.port = _active.port;
    cfg.broker.address.transport = MQTT_TRANSPORT_OVER_TCP;  // plain MQTT only, no TLS
    cfg.session.protocol_ver = MQTT_PROTOCOL_V_3_1_1;
    cfg.session.keepalive = 60;
    cfg.session.last_will.topic = _availability_topic.c_str();
    cfg.session.last_will.msg = kOffline;
    cfg.session.last_will.qos = 0;
    cfg.session.last_will.retain = 1;
    cfg.credentials.client_id = _client_id.c_str();
    if (_active.username.length() > 0) cfg.credentials.username = _active.username.c_str();
    if (_active.password.length() > 0) cfg.credentials.authentication.password = _active.password.c_str();
    cfg.network.reconnect_timeout_ms = 10000;
    cfg.network.timeout_ms = 10000;
    // Below the HID task (5) and the USB library task (2), as the log task (ADR 0012);
    // the esp-mqtt default is 5
    cfg.task.priority = 1;
    cfg.task.stack_size = 6144;
    // Receive buffer: the board subscribes to nothing. Output: a whole UPS state message (US-169)
    cfg.buffer.size = 1024;
    cfg.buffer.out_size = MQTT_OUT_BUFFER_SIZE;
    // The heap of the messages waiting to be sent stops growing here
    cfg.outbox.limit = MQTT_OUTBOX_LIMIT;

    _connected.store(false);
    _seen_connects = _connects.load();
    _seen_disconnects = _disconnects.load();
    _seen_errors = _errors.load();
    _log.reset(_broker);

    _client = esp_mqtt_client_init(&cfg);
    if (_client && esp_mqtt_client_register_event(_client, MQTT_EVENT_ANY, &MqttConnection::onEvent, this) == ESP_OK &&
        esp_mqtt_client_start(_client) == ESP_OK) {
        _start_failed = false;
        _running.store(true);
        setState(MqttState::Connecting, "");
        return;
    }
    if (_client) esp_mqtt_client_destroy(_client);
    _client = nullptr;
    _next_start = now + START_RETRY_MS;
    if (!_start_failed) {
        _start_failed = true;
        AppLogger::log("ERROR", "[MQTT] Cannot start the MQTT client: not enough memory");
    }
    setState(MqttState::Error, "Cannot start the MQTT client: not enough memory");
}

void MqttConnection::stop() {
    if (!_client) return;
    // The broker would publish the Last Will only after the keepalive: tell it now
    if (_connected.load()) publishNow(_availability_topic.c_str(), kOffline, 0, true);
    esp_mqtt_client_stop(_client);
    esp_mqtt_client_destroy(_client);
    _client = nullptr;
    _running.store(false);
    _connected.store(false);
    // The config buffer of the discovery, if a removal was the last message
    _ha_json.reset();
    setState(MqttState::Idle, "");
}

bool MqttConnection::publish(const char* topic, const char* payload, size_t len) {
    if (!_client || !_connected.load()) return false;
    // store true: without it esp-mqtt does not queue a QoS 0 message
    if (esp_mqtt_client_enqueue(_client, topic, payload, (int)len, 0, 0, true) < 0) {
        _failed++;
        return false;
    }
    _published++;
    return true;
}

bool MqttConnection::publishNow(const char* topic, const char* payload, size_t len, bool retain) {
    if (!_client || !_connected.load()) return false;
    return esp_mqtt_client_publish(_client, topic, payload, (int)len, 0, retain ? 1 : 0) >= 0;
}

void MqttConnection::handleEvents() {
    // Lost first, then the reason: "lost, reconnecting" comes before "Cannot connect"
    uint32_t disconnects = _disconnects.load();
    if (disconnects != _seen_disconnects) {
        _seen_disconnects = disconnects;
        String line = _log.onLost();
        if (line.length() > 0) AppLogger::log("WARN", "%s", line.c_str());
        if (_state == MqttState::Connected) setState(MqttState::Connecting, "");
    }
    uint32_t errors = _errors.load();
    if (errors != _seen_errors) {
        _seen_errors = errors;
        String reason = mqttConnectErrorText(_error_connack.load(), _error_errno.load(), _error_tcp.load());
        String line = _log.onError(reason, _error_session_up.load());
        if (line.length() > 0) AppLogger::log("WARN", "%s", line.c_str());
        if (!_connected.load()) setState(MqttState::Error, reason);
    }
    uint32_t connects = _connects.load();
    if (connects != _seen_connects) {
        _seen_connects = connects;
        if (_connected.load()) {
            String line = _log.onConnected();
            if (line.length() > 0) AppLogger::log("INFO", "%s", line.c_str());
            setState(MqttState::Connected, "");
            // A new session: the retained values go out again (US-169)
            std::lock_guard<std::mutex> lock(_slot_mutex);
            _slots.reconnected();
            _discovery.reconnected();
        }
    }
}

void MqttConnection::onEvent(void* arg, esp_event_base_t, int32_t id, void* data) {
    // MQTT task: atomic flags only, no logging (its stack is sized for esp-mqtt)
    MqttConnection* self = static_cast<MqttConnection*>(arg);
    esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(data);
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        esp_mqtt_client_enqueue(event->client, self->_availability_topic.c_str(), kOnline, 0, 0, 1, true);
        self->_connected.store(true);
        self->_connects.fetch_add(1);
        break;
    case MQTT_EVENT_DISCONNECTED:
        self->_connected.store(false);
        self->_disconnects.fetch_add(1);
        break;
    case MQTT_EVENT_ERROR:
        // A dropped session reports its transport error before MQTT_EVENT_DISCONNECTED
        self->_error_session_up.store(self->_connected.load());
        if (event->error_handle) {
            const esp_mqtt_error_codes_t* e = event->error_handle;
            self->_error_connack.store(e->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED ? (int)e->connect_return_code : 0);
            self->_error_tcp.store(e->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT);
            self->_error_errno.store(e->esp_transport_sock_errno);
        }
        self->_errors.fetch_add(1);
        break;
    default:
        break;
    }
}
