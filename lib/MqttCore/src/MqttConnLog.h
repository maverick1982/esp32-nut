#ifndef MQTT_CONN_LOG_H
#define MQTT_CONN_LOG_H

#include <Arduino.h>

/**
 * @brief Text of a failed connection, and the [MQTT] lines the board writes about its own
 * connection (US-168). Pure logic, native tests.
 *
 * The lines stay in the System Log and go to syslog, never to MQTT (tag() rule of ADR 0012).
 * One line per failure period, not one per reconnection attempt: "lost, reconnecting" when an
 * open session drops, or the first reason when the client never connected; then nothing
 * until "Connected" ends the period. The retries fail with varying reasons (another errno,
 * the broker back with a refusal): the Web UI shows the last one, the log does not repeat it.
 */

// connack_code: CONNACK return code of MQTT 3.1.1 (1-5, esp_mqtt_connect_return_code_t);
// tcp_error: the transport failed (no TCP connection), sock_errno its errno when known
inline String mqttConnectErrorText(int connack_code, int sock_errno, bool tcp_error) {
    switch (connack_code) {
    case 1: return String("Connection refused: unacceptable protocol version");
    case 2: return String("Connection refused: identifier rejected");
    case 3: return String("Connection refused: server unavailable");
    case 4: return String("Connection refused: bad username or password");
    case 5: return String("Connection refused: not authorized");
    default: break;
    }
    if (tcp_error) {
        if (sock_errno != 0) return String("Broker unreachable (errno ") + String(sock_errno) + ")";
        return String("Broker unreachable");
    }
    return String("Connection failed");
}

class MqttConnLog {
public:
    // A new client (start or new broker settings): a new history
    void reset(const String& broker) {
        _broker = broker;
        _connected = false;
        _period_logged = false;
    }

    // Each call returns the line to log, or an empty string
    String onConnected() {
        if (_connected) return String("");
        _connected = true;
        _period_logged = false;
        return String("[MQTT] Connected to ") + _broker;
    }

    String onLost() {
        if (!_connected) return String("");
        _connected = false;
        if (_period_logged) return String("");
        _period_logged = true;
        return String("[MQTT] Connection to ") + _broker + " lost, reconnecting";
    }

    // session_up: the error came while the session was still open, i.e. the transport error
    // that esp-mqtt reports just before the disconnection: onLost() writes that line
    String onError(const String& reason, bool session_up) {
        if (session_up || _period_logged) return String("");
        _period_logged = true;
        return String("[MQTT] Cannot connect to ") + _broker + ": " + reason;
    }

private:
    String _broker;
    bool _connected = false;
    // A line was written for the current failure period
    bool _period_logged = false;
};

#endif  // MQTT_CONN_LOG_H
