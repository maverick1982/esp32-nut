#ifndef MQTT_RUN_RULE_H
#define MQTT_RUN_RULE_H

#include <stdint.h>

/**
 * @brief When the MQTT client runs (US-168). Pure logic, native tests.
 *
 * The client is shared by independent uses, each with its own switch: the System Log,
 * the UPS state (US-169) and the Home Assistant discovery (US-170), which also keeps the
 * client running until the removal of its entities has gone out. It runs only while at least one use is on and the
 * broker is set, so a board that does not use MQTT has no MQTT task and no connection.
 * It starts only with a station or Ethernet link (never in AP mode); once running, a lost
 * link does not stop it, esp-mqtt reconnects by itself. New broker settings restart it.
 * A restart of the board is a wanted disconnection: once announced the client stops (stop()
 * publishes offline first) and never starts again.
 */
enum MqttUse : uint8_t {
    MQTT_USE_LOG = 1,
    MQTT_USE_STATE = 2,
    MQTT_USE_DISCOVERY = 4,
};

enum class MqttRunAction : uint8_t { None, Start, Stop, Restart };

// Longest wait of a restart for the offline message: the log task reaches poll() at least once
// a second (LogDispatcher::run), then publishes offline and stops the client. A broker that does
// not answer never holds the restart longer: the Last Will says offline later
static const uint32_t MQTT_RESTART_WAIT_MS = 3000;

// A restart waits for the client only while the broker holds a session: without one nobody
// hears offline, and esp-mqtt may sit in its reconnect pause, so the wait would only delay the
// restart (field test: +2.6 s with the broker down)
inline bool mqttRestartNeedsWait(bool running, bool connected) {
    return running && connected;
}

// The uses switched on, plus the discovery while a removal of Home Assistant entities is
// queued (US-170): switching the last use off does not stop the client before they go out
inline uint8_t mqttEffectiveUses(uint8_t uses, bool cleanup_pending) {
    return (uint8_t)(uses | (cleanup_pending ? MQTT_USE_DISCOVERY : 0));
}

inline MqttRunAction decideMqttRun(bool configured, uint8_t uses, bool network_up, bool running,
                                   bool settings_changed, bool restarting = false) {
    if (restarting) return running ? MqttRunAction::Stop : MqttRunAction::None;
    const bool wanted = configured && uses != 0;
    if (running) {
        if (!wanted) return MqttRunAction::Stop;
        if (!settings_changed) return MqttRunAction::None;
        // Without a link the new client would only wait: it starts once the link is up
        return network_up ? MqttRunAction::Restart : MqttRunAction::Stop;
    }
    return (wanted && network_up) ? MqttRunAction::Start : MqttRunAction::None;
}

#endif  // MQTT_RUN_RULE_H
