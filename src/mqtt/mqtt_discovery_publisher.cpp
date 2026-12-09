#include "mqtt/mqtt_discovery_publisher.h"
#include "mqtt/mqtt_connection.h"
#include "network/network_manager.h"
#include "MqttRunRule.h"

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "dev"
#endif

void MqttDiscoveryPublisher::begin(MqttConnection* connection, const AppNetworkManager* network) {
    _connection = connection;
    _network = network;
}

void MqttDiscoveryPublisher::configure(const MqttDiscoverySettings& settings, bool state_enabled) {
    MqttDiscoveryTarget t;
    const bool post = _planner.configure(settings, state_enabled, t);
    if (!_connection) return;
    // The target before the use bit: switching off, the pending removals keep the client
    // running before the bit goes, so the owner task never sees a moment with neither and
    // never stops with the removals unsent
    if (post) _connection->postDiscovery(t, _planner.device());
    _connection->setUse(MQTT_USE_DISCOVERY, _planner.active());
}

void MqttDiscoveryPublisher::stateValues(const MqttStateValue* values, size_t n) {
    MqttDiscoveryIdentity identity;
    identity.sw = FIRMWARE_VERSION;
    if (_network) {
        identity.device_id = _network->deviceId();
        // Without a link the planner keeps the last name and address
        if (_network->isConnected() && !_network->isApMode()) {
            identity.name = _network->hostname();
            identity.url = String("http://") + _network->localIP() + "/";
        }
    }
    MqttDiscoveryTarget t;
    if (_planner.stateValues(identity, values, n, t) && _connection) _connection->postDiscovery(t, _planner.device());
}
