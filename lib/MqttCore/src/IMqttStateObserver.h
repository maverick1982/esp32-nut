#ifndef I_MQTT_STATE_OBSERVER_H
#define I_MQTT_STATE_OBSERVER_H

#include <stddef.h>
#include "MqttStateJson.h"

/**
 * @brief Told about every copy of the UPS variables the UPS state publisher makes (US-170):
 * the Home Assistant discovery reads which variables the UPS exposes from there, without a
 * second read under the data lock. Called in the loopTask; values are valid only during the
 * call.
 */
class IMqttStateObserver {
public:
    virtual ~IMqttStateObserver() {}
    virtual void stateValues(const MqttStateValue* values, size_t n) = 0;
};

#endif  // I_MQTT_STATE_OBSERVER_H
