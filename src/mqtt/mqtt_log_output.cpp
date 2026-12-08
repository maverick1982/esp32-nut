#include "mqtt/mqtt_log_output.h"
#include "mqtt/mqtt_connection.h"
#include "network/ntp_clock.h"
#include "core/app_logger.h"
#include "BoardTime.h"
#include "LogRecordJson.h"
#include "MqttLogChange.h"
#include "MqttRunRule.h"

void MqttLogOutput::begin(MqttConnection* connection, const NtpClock* clock) {
    _connection = connection;
    _clock = clock;
}

void MqttLogOutput::configure(const MqttLogSettings& settings, const String& who) {
    std::lock_guard<std::mutex> lock(_mutex);
    _pending = sanitize(settings);
    _pending_who = who;
    _has_pending = true;
}

LogOutputStats MqttLogOutput::statsCopy() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _stats_copy;
}

bool MqttLogOutput::wanted() const {
    if (_active.enabled) return true;
    if (_connection && _connection->needsPoll()) return true;
    std::lock_guard<std::mutex> lock(_mutex);
    return _has_pending;
}

bool MqttLogOutput::ready() const {
    return _active.enabled && _connection && _connection->connected();
}

void MqttLogOutput::apply(const MqttLogSettings& s, const String& who) {
    MqttLogChangeLog change = planMqttLogChange(_active, s, who);
    // The broker gets nothing after the output is off: tell it now, if it is connected
    if (change.to_old.length() > 0 && ready()) publishNow(change.to_old.c_str());
    _active = s;
    _enabled_at = millis();
    _filter.configure(s.min_level, s.rate);
    // Notice: queued, so it waits until the broker is connected (LogFanout::shouldHold)
    if (change.to_new.length() > 0) AppLogger::logNotice("INFO", "%s", change.to_new.c_str());
    if (change.local.length() > 0) AppLogger::log("INFO", "%s", change.local.c_str());
}

void MqttLogOutput::poll(uint32_t now) {
    MqttLogSettings next;
    String who;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (_has_pending) {
            next = _pending;
            who = _pending_who;
            _has_pending = false;
            changed = true;
        }
    }
    if (changed) apply(next, who);
    if (_connection) {
        // Turned off: the connection publishes "offline" and stops the client in this poll
        _connection->setUse(MQTT_USE_LOG, _active.enabled);
        _connection->poll(now);
    }
    std::lock_guard<std::mutex> lock(_mutex);
    _stats_copy = _stats;
}

bool MqttLogOutput::boardTime(uint32_t uptime_ms, char* out, size_t len) const {
    int64_t ms = 0;
    if (!_clock || !_clock->epochMsAt(uptime_ms, ms)) return false;
    struct tm local;
    struct tm utc;
    NtpClock::localTm(ms, local);
    NtpClock::utcTm(ms, utc);
    return formatBoardTime(local, utc, (uint16_t)(((ms % 1000) + 1000) % 1000), out, len) > 0;
}

void MqttLogOutput::publishNow(const char* msg) {
    LogRecord r;
    r.id = 0;  // sent outside the System Log queue
    r.uptime_ms = millis();
    r.level = LogLevel::INFO;
    r.notice = true;
    strncpy(r.msg, msg, sizeof(r.msg) - 1);
    r.msg[sizeof(r.msg) - 1] = '\0';
    char time[BOARD_TIME_LEN + 1];
    char payload[MQTT_LOG_PAYLOAD_MAX];
    size_t n = formatLogRecordJson(payload, sizeof(payload), r, boardTime(r.uptime_ms, time, sizeof(time)) ? time : nullptr);
    if (n > 0 && _connection->publishNow(_connection->logTopic().c_str(), payload, n, false)) {
        _stats.sent++;
    } else {
        _stats.failed++;
    }
}

bool MqttLogOutput::deliver(const LogRecord& record) {
    char time[BOARD_TIME_LEN + 1];
    char payload[MQTT_LOG_PAYLOAD_MAX];
    size_t n = formatLogRecordJson(payload, sizeof(payload), record,
                                   boardTime(record.uptime_ms, time, sizeof(time)) ? time : nullptr);
    return n > 0 && _connection->publish(_connection->logTopic().c_str(), payload, n);
}
