#ifndef CORE_LOG_DISPATCHER_H
#define CORE_LOG_DISPATCHER_H

#include <Arduino.h>
#include <mutex>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "LogFanout.h"

/**
 * @brief Logging core of the system module (issue #69): one queue, one task, several
 * remote outputs.
 *
 * AppLogger hands every line to submit(), which copies it into a fixed-size queue and
 * never waits: a full queue drops the line and counts it. The log task drains the queue
 * into the LogFanout, so the USB task and the NUT server never wait on the network.
 * The serial line and the System Log of the Web UI stay synchronous in AppLogger, as
 * before. The decisions (hold at boot, level, rate limit) are in LogFanout (native
 * tests); this class only owns the FreeRTOS queue and task.
 *
 * Lifetime (US-151): the queue (about 10 KB) and the task (4 KB of stack) exist only while
 * an output wants them. open() and start() create them, at boot with an output enabled
 * in NVS or when the Web UI turns one on; once no output wants them (LogFanout::anyWanted)
 * the log task removes the forwarder, deletes the queue and deletes itself. Nobody ever
 * waits for the task. Lock order: _life, then the AppLogger mutex (setForwarder, log),
 * never the opposite: submit() runs under the AppLogger mutex and takes no lock.
 */
class LogDispatcher {
public:
    static const UBaseType_t QUEUE_LENGTH = 40;

    // Creates the queue and hands AppLogger the forwarder: call before the first line in
    // setup() when an output is enabled, so the boot lines are kept. Idempotent
    bool open();
    // Outputs are registered once at boot, enabled or not
    bool addOutput(ILogOutput* out) { return _fanout.add(out); }
    // Creates the queue if needed and starts the task, after the outputs have their
    // settings. Idempotent: with the task alive it only returns true, the task applies the
    // pending settings in its next poll(). false: no memory, nothing left allocated
    bool start();

    // From AppLogger, any task: never blocks. notice: a change of the remote logging
    // itself, which skips the minimum level and the rate limit (LogRecord::notice)
    // uptime_ms: millis() of the line as kept by AppLogger, so the remote outputs and the
    // System Log page show the same time (US-118). id: the id of the line in the System Log
    void submit(const char* level, const char* msg, bool notice, uint32_t uptime_ms, uint32_t id);

    // Lines lost because the queue was full
    uint32_t queueDrops() const { return _queue_drops; }

    // Adapter for AppLogger::setForwarder()
    static void forward(void* self, const char* level, const char* msg, bool notice, uint32_t uptime_ms,
                        uint32_t id) {
        static_cast<LogDispatcher*>(self)->submit(level, msg, notice, uptime_ms, id);
    }

private:
    static void taskEntry(void* arg);
    void run();
    // Under _life
    bool openLocked();
    void closeLocked();
    // Log task: frees the queue when no output wants it; true when the task must end
    bool stopIfIdle();

    // Guards _queue and _task between the loopTask (start) and the log task (stopIfIdle)
    std::mutex _life;
    QueueHandle_t _queue = nullptr;
    TaskHandle_t _task = nullptr;
    LogFanout _fanout;
    volatile uint32_t _queue_drops = 0;
    uint32_t _reported_drops = 0;
};

#endif // CORE_LOG_DISPATCHER_H
