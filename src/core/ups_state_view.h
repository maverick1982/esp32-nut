#ifndef UPS_STATE_VIEW_H
#define UPS_STATE_VIEW_H

#include <Arduino.h>
#include <vector>
#include "IMqttUpsView.h"

class IUpsSource;
class NUTServer;

/**
 * @brief The UPS as the MQTT state publisher reads it (US-169): the app-side adapter of
 * IMqttUpsView (ADR 0010), so the mqtt module depends neither on IUpsSource nor on the NUT
 * server. The variables are those of LIST VAR, with the type of GET TYPE
 * (NUTServer::listVars()): MQTT publishes exactly what a NUT client sees. loopTask only, as
 * the NUT server.
 */
class UpsStateView : public IMqttUpsView {
public:
    void begin(const IUpsSource* ups, const NUTServer* server);

    bool available() const override;
    String status() const override;
    void vars(std::vector<MqttStateValue>& out) const override;

private:
    const IUpsSource* _ups = nullptr;
    const NUTServer* _server = nullptr;
};

#endif  // UPS_STATE_VIEW_H
