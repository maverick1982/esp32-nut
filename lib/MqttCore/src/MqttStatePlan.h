#ifndef MQTT_STATE_PLAN_H
#define MQTT_STATE_PLAN_H

#include <Arduino.h>

/**
 * @brief When the UPS state goes out (US-169). Pure logic, native tests.
 *
 * <base>/ups_connected says whether the board has values to publish; <base>/status and
 * <base>/state carry them. The values go out every interval and at once when ups.status
 * changes; with the UPS missing or its data stale nothing but ups_connected false, so no
 * old value is ever published as current. All three are retained.
 */

struct MqttStatePublish {
    bool ups_connected;  // publish ups_connected (true when values follow)
    bool values;         // publish status and state
};

class MqttStatePlanner {
public:
    MqttStatePlanner() { reset(); }

    // The use was switched off: the next round starts from scratch
    void reset() {
        _started = false;
        _available = false;
        _status = String();
        _last_ms = 0;
    }

    MqttStatePublish next(bool available, const String& status, uint32_t now_ms, uint32_t interval_ms) {
        MqttStatePublish p = { false, false };
        if (!_started || available != _available) {
            _started = true;
            _available = available;
            p.ups_connected = true;
            p.values = available;
        } else if (available) {
            // Unsigned difference: right across the millis() wrap
            p.values = status != _status || (uint32_t)(now_ms - _last_ms) >= interval_ms;
        }
        if (p.values) {
            _status = status;
            _last_ms = now_ms;
        }
        return p;
    }

private:
    bool _started;
    bool _available;
    String _status;
    uint32_t _last_ms;
};

#endif  // MQTT_STATE_PLAN_H
