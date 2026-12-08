#ifndef LOG_OUTPUT_H
#define LOG_OUTPUT_H

#include <stdint.h>
#include "LogLevel.h"
#include "LogOutputFilter.h"

/**
 * @brief One log line on its way to the remote outputs, and the output interface
 * (issue #69).
 *
 * The record has a fixed size, so the logger copies it into a queue without
 * allocating: AppLogger::log() runs in the loopTask and in the USB task and must never
 * wait on the network. Messages longer than the buffer are cut.
 */
static const size_t LOG_RECORD_MSG = 240;

struct LogRecord {
    // Id of the line in the System Log (AppLogger), the "id" of GET /api/logs; 0 for the lines
    // the log task makes itself, which are not in the System Log (US-168)
    uint32_t id;
    uint32_t uptime_ms;
    LogLevel level;
    // Change of the remote logging itself (enabled, level changed): it passes the
    // minimum level and the rate limit, and syslog sends it with severity "notice"
    bool notice;
    char msg[LOG_RECORD_MSG];
};

struct LogOutputStats {
    uint32_t sent;          // delivered to the transport
    uint32_t failed;        // the transport refused it (no route, socket error)
    uint32_t rate_limited;  // refused by the rate limit
    uint32_t not_ready;     // dropped while the output could not deliver (no network)
};

/**
 * A remote output: syslog today, MQTT later. Called only by the log task, so an
 * implementation needs no locking for its delivery state; settings changed from the
 * web server are applied by the output itself in poll().
 */
class ILogOutput {
public:
    virtual ~ILogOutput() {}

    virtual const char* name() const = 0;
    // Prefix of the lines the output writes about itself in the System Log (send
    // failed, host not resolved), e.g. "[SYSLOG]". LogFanout does not hand those lines
    // back to the same output, which would loop on its own errors; other outputs still
    // receive them (ADR 0012)
    virtual const char* tag() const = 0;
    virtual bool enabled() const = 0;
    // The output needs the log queue and task: enabled, or with a settings change not
    // applied yet. Called by the log task only; when no output wants them, the task frees
    // the queue and itself (US-151)
    virtual bool wanted() const { return enabled(); }
    // Once per log task iteration: apply new settings, refresh name resolution
    virtual void poll(uint32_t now) = 0;
    // false while the output cannot deliver yet (network down, host not resolved)
    virtual bool ready() const = 0;
    // millis() when the output was last enabled or reconfigured: the log task keeps the
    // lines for a while after it, as after the boot (LogFanout::shouldHold)
    uint32_t enabledAt() const { return _enabled_at; }
    // true when the transport accepted the line
    virtual bool deliver(const LogRecord& record) = 0;

    LogOutputFilter& filter() { return _filter; }
    LogOutputStats& stats() { return _stats; }
    const LogOutputStats& stats() const { return _stats; }

protected:
    LogOutputFilter _filter;
    LogOutputStats _stats = { 0, 0, 0, 0 };
    uint32_t _enabled_at = 0;
};

#endif // LOG_OUTPUT_H
