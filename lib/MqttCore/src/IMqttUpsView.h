#ifndef I_MQTT_UPS_VIEW_H
#define I_MQTT_UPS_VIEW_H

#include <Arduino.h>
#include <vector>
#include "MqttStateJson.h"

/**
 * @brief What the UPS state publisher reads (US-169): the consumer-facing view the mqtt
 * module needs, implemented in app on top of IUpsSource and the NUT server (ADR 0010). Read
 * from the loopTask; each call takes the data lock for its own copy only.
 */
class IMqttUpsView {
public:
    virtual ~IMqttUpsView() {}
    // The NUT server would serve the values: false when it answers DATA-STALE
    virtual bool available() const = 0;
    // The NUT status string (ups.status)
    virtual String status() const = 0;
    // The variables of LIST VAR with the type of GET TYPE; empty when not available
    virtual void vars(std::vector<MqttStateValue>& out) const = 0;
};

#endif  // I_MQTT_UPS_VIEW_H
