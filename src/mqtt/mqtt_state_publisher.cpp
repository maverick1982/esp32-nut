#include "mqtt/mqtt_state_publisher.h"
#include "mqtt/mqtt_connection.h"
#include "core/app_logger.h"
#include "MqttRunRule.h"
#include <new>

// How often the loopTask looks at the UPS: a change of ups.status goes out within this time
// (plus the log task's second), far below the interval
static const uint32_t SAMPLE_MS = 250;

void MqttStatePublisher::begin(const IMqttUpsView* view, MqttConnection* connection, IMqttStateObserver* observer) {
    _view = view;
    _connection = connection;
    _observer = observer;
}

void MqttStatePublisher::configure(const MqttStateSettings& settings) {
    const bool was_on = _settings.enabled;
    _settings = sanitize(settings);
    if (!_connection) return;
    _connection->setUse(MQTT_USE_STATE, _settings.enabled);
    if (_settings.enabled == was_on) return;
    // On: everything goes out at the next loop(). Off: nothing left to send
    _planner.reset();
    _sample_now = true;
    _status = String();
    _vars = 0;
    _too_large_logged = false;
    _no_memory_logged = false;
    if (_settings.enabled) return;
    _connection->clearSlots();
    _connection->forgetStatePublished();
    _json.reset();
    std::vector<MqttStateValue>().swap(_values);
}

MqttStatePublisher::Snapshot MqttStatePublisher::snapshot() const {
    Snapshot s;
    s.ups_available = _view && _view->available();
    s.status = _status;
    s.vars = _vars;
    return s;
}

void MqttStatePublisher::loop(uint32_t now) {
    if (!_settings.enabled || !_view || !_connection) return;
    if (!_sample_now && (uint32_t)(now - _last_sample) < SAMPLE_MS) return;
    _sample_now = false;
    _last_sample = now;

    const bool available = _view->available();
    const String status = available ? _view->status() : String();
    const MqttStatePublish p = _planner.next(available, status, now, (uint32_t)_settings.interval_s * 1000UL);
    if (p.ups_connected) {
        // Lost: the old values are not sent again after a reconnection either
        if (!available) {
            _connection->clearSlots();
            _status = String();
            _vars = 0;
        }
        _connection->post(MqttSlot::UpsConnected, available ? String("true") : String("false"));
    }
    if (p.values) publishValues(status);
}

void MqttStatePublisher::publishValues(const String& status) {
    _connection->post(MqttSlot::Status, status);
    _status = status;
    _view->vars(_values);
    // The data went stale between the two reads: the next round says so
    if (_values.empty()) return;
    if (_observer) _observer->stateValues(_values.data(), _values.size());
    if (!formatState()) {
        // Not the previous JSON next to a newer status after a reconnection
        _connection->dropSlot(MqttSlot::State);
        _vars = 0;
        return;
    }
    _vars = (uint16_t)_values.size();
    _connection->post(MqttSlot::State, String(_json.get()));
}

// The JSON of _values in _json; false, with one [MQTT] line, when it is not available
bool MqttStatePublisher::formatState() {
    if (!_json) _json.reset(new (std::nothrow) char[MQTT_STATE_JSON_MAX]);
    if (!_json) {
        if (!_no_memory_logged) {
            _no_memory_logged = true;
            AppLogger::log("WARN", "[MQTT] UPS state not published: no memory for %u bytes",
                           (unsigned)MQTT_STATE_JSON_MAX);
        }
        return false;
    }
    _no_memory_logged = false;
    if (formatMqttStateJson(_values.data(), _values.size(), _json.get(), MQTT_STATE_JSON_MAX) == 0) {
        if (!_too_large_logged) {
            _too_large_logged = true;
            AppLogger::log("WARN", "[MQTT] UPS state not published: %u variables need more than %u bytes",
                           (unsigned)_values.size(), (unsigned)MQTT_STATE_JSON_MAX);
        }
        return false;
    }
    _too_large_logged = false;
    return true;
}
