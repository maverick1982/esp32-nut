#ifndef MQTT_STATE_PUBLISHER_H
#define MQTT_STATE_PUBLISHER_H

#include <Arduino.h>
#include <memory>
#include <vector>
#include "IMqttUpsView.h"
#include "IMqttStateObserver.h"
#include "MqttStateJson.h"
#include "MqttStatePlan.h"
#include "MqttStateSettings.h"

class MqttConnection;

/**
 * @brief UPS state on MQTT (US-169, issue #69): the second use of the shared client, in the
 * mqtt module. Publishes <base>/ups_connected, <base>/status (the NUT status string) and
 * <base>/state (the JSON of the variables of LIST VAR), all retained, every interval and at
 * once on a change of ups.status; with the UPS missing or its data stale only
 * ups_connected false (MqttStatePlan.h).
 *
 * Runs in the loopTask, like the NUT server it reads through IMqttUpsView: the data lock is
 * held only while the variables are copied (NUTServer::listVars()). It never calls esp-mqtt:
 * the payloads go to the slots of MqttConnection, which the log task sends (ADR 0012), at
 * the latest within a second. A JSON larger than MQTT_STATE_JSON_MAX is not published: one
 * [MQTT] line until a publish succeeds again, never a truncated payload, and the previous
 * one is not sent again after a reconnection. The JSON buffer and the copied variables take
 * memory only while the use is on.
 */
class MqttStatePublisher {
public:
    // observer (optional): told about every copy of the variables (Home Assistant discovery)
    void begin(const IMqttUpsView* view, MqttConnection* connection, IMqttStateObserver* observer = nullptr);
    // loopTask (web server or boot): switches the use on or off at once
    void configure(const MqttStateSettings& settings);
    const MqttStateSettings& settings() const { return _settings; }
    void loop(uint32_t now);

    // For the Web UI (loopTask)
    struct Snapshot {
        bool ups_available;  // now
        String status;       // last status published, empty when none
        uint16_t vars;       // variables of the last state published, 0 when none
    };
    Snapshot snapshot() const;

private:
    void publishValues(const String& status);
    bool formatState();

    const IMqttUpsView* _view = nullptr;
    MqttConnection* _connection = nullptr;
    IMqttStateObserver* _observer = nullptr;
    MqttStateSettings _settings = mqttStateDefaults();
    MqttStatePlanner _planner;
    bool _sample_now = true;
    uint32_t _last_sample = 0;
    String _status;
    uint16_t _vars = 0;
    bool _too_large_logged = false;
    bool _no_memory_logged = false;
    std::vector<MqttStateValue> _values;
    std::unique_ptr<char[]> _json;  // MQTT_STATE_JSON_MAX bytes, allocated at the first publish
};

#endif  // MQTT_STATE_PUBLISHER_H
