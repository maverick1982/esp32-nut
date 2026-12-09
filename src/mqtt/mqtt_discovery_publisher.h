#ifndef MQTT_DISCOVERY_PUBLISHER_H
#define MQTT_DISCOVERY_PUBLISHER_H

#include <Arduino.h>
#include "IMqttStateObserver.h"
#include "MqttDiscoveryPlanner.h"

class MqttConnection;
class AppNetworkManager;

/**
 * @brief Home Assistant discovery (US-170, issue #69): the third use of the shared client,
 * in the mqtt module. Active only while "Publish UPS state" is on too.
 *
 * Adapter in the loopTask: it gets the copies of the UPS variables from the UPS state
 * publisher (IMqttStateObserver) and the identity of the board from the network, lets
 * MqttDiscoveryPlanner decide, and hands the targets to MqttConnection; the log task builds
 * and sends the configs, and removes the entities that are no longer wanted
 * (MqttDiscoveryQueue.h). It never calls esp-mqtt.
 */
class MqttDiscoveryPublisher : public IMqttStateObserver {
public:
    void begin(MqttConnection* connection, const AppNetworkManager* network);
    // loopTask (web server or boot): the discovery settings and whether the UPS state is on
    void configure(const MqttDiscoverySettings& settings, bool state_enabled);
    const MqttDiscoverySettings& settings() const { return _planner.settings(); }

    void stateValues(const MqttStateValue* values, size_t n) override;

private:
    MqttConnection* _connection = nullptr;
    const AppNetworkManager* _network = nullptr;
    MqttDiscoveryPlanner _planner;
};

#endif  // MQTT_DISCOVERY_PUBLISHER_H
