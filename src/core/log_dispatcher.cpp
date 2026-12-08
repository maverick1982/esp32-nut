#include "core/log_dispatcher.h"
#include "core/app_logger.h"
#include <string.h>

bool LogDispatcher::open() {
    std::lock_guard<std::mutex> lock(_life);
    return openLocked();
}

bool LogDispatcher::openLocked() {
    if (_queue) return true;
    _queue = xQueueCreate(QUEUE_LENGTH, sizeof(LogRecord));
    if (!_queue) return false;
    _queue_drops = 0;
    _reported_drops = 0;
    AppLogger::setForwarder(&LogDispatcher::forward, this);
    return true;
}

void LogDispatcher::closeLocked() {
    // Once setForwarder() returns no task is inside submit(), which runs under the same
    // AppLogger mutex, and none will enter it: the queue can go. A writer waits at most
    // for this assignment
    AppLogger::setForwarder(nullptr, nullptr);
    if (_queue) vQueueDelete(_queue);
    _queue = nullptr;
    _task = nullptr;
}

bool LogDispatcher::start() {
    std::lock_guard<std::mutex> lock(_life);
    if (_task) return true;
    if (!openLocked()) {
        AppLogger::log("ERROR", "[LOG] Log queue creation failed: remote logging off");
        return false;
    }
    // Below the HID task (5) and the USB library task (2): logging never delays the UPS.
    // 6 KB of stack: 4 KB left 484 bytes free in US-152, with an IP literal and a healthy
    // network, before the DNS lookup and the error lines this task logs itself (US-154)
    BaseType_t ok = xTaskCreatePinnedToCore(taskEntry, "log_out", 6144, this, 1, &_task, tskNO_AFFINITY);
    if (ok != pdPASS) {
        closeLocked();
        AppLogger::log("ERROR", "[LOG] Log task creation failed: remote logging off");
        return false;
    }
    return true;
}

bool LogDispatcher::stopIfIdle() {
    std::lock_guard<std::mutex> lock(_life);
    // A Web UI change may have arrived since the check in run(): start() returned true
    // because this task was alive, so it must go on
    if (_fanout.anyWanted()) return false;
    closeLocked();
    return true;
}

void LogDispatcher::submit(const char* level, const char* msg, bool notice, uint32_t uptime_ms, uint32_t id) {
    if (!_queue) return;
    LogRecord r;
    r.id = id;
    r.uptime_ms = uptime_ms;
    r.level = logLevelOf(level);
    r.notice = notice;
    strncpy(r.msg, msg ? msg : "", sizeof(r.msg) - 1);
    r.msg[sizeof(r.msg) - 1] = '\0';
    if (xQueueSend(_queue, &r, 0) != pdTRUE) {
        _queue_drops = _queue_drops + 1;
    }
}

void LogDispatcher::taskEntry(void* arg) {
    static_cast<LogDispatcher*>(arg)->run();
    // No member is touched after run(): a new task may already own the dispatcher
    vTaskDelete(nullptr);
}

void LogDispatcher::run() {
    LogRecord r;
    for (;;) {
        uint32_t now = millis();
        _fanout.poll(now);

        // Every output off, settings applied (the previous server was told in poll()):
        // the queue and this task are freed (US-151)
        if (!_fanout.anyWanted() && stopIfIdle()) return;

        // Lines lost on a full queue: one line with the count, once per batch
        uint32_t drops = _queue_drops;
        if (drops != _reported_drops) {
            LogRecord lost;
            lost.id = 0;  // not a System Log line
            lost.uptime_ms = now;
            lost.level = LogLevel::WARN;
            lost.notice = false;
            snprintf(lost.msg, sizeof(lost.msg), "[LOG] %lu lines lost: log queue full",
                     (unsigned long)(drops - _reported_drops));
            _reported_drops = drops;
            _fanout.deliver(lost, now);
        }

        // Boot or new settings: keep the lines while an enabled output is not ready yet
        if (_fanout.shouldHold(now)) {
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }
        if (xQueueReceive(_queue, &r, pdMS_TO_TICKS(1000)) == pdTRUE) {
            _fanout.deliver(r, millis());
        }
    }
}
