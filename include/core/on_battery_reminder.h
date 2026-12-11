#ifndef CORE_ON_BATTERY_REMINDER_H
#define CORE_ON_BATTERY_REMINDER_H

#include <stdint.h>

// Schedules recurring notifications while the UPS remains on battery.
class OnBatteryReminder {
public:
    // The first battery sample starts the interval; zero disables reminders.
    // Accumulate elapsed time so even intervals longer than millis()'s half-range work.
    bool due(bool onBattery, uint16_t intervalMinutes, uint32_t nowMs) {
        if (!onBattery || intervalMinutes == 0) {
            reset();
            return false;
        }
        if (!_active) {
            _active = true;
            _lastCheckMs = nowMs;
            _elapsedMs = 0;
            return false;
        }
        _elapsedMs += (uint32_t)(nowMs - _lastCheckMs);
        _lastCheckMs = nowMs;
        return _elapsedMs >= (uint64_t)intervalMinutes * 60000ULL;
    }

    // Call once the notification has been queued.
    void notified(uint32_t nowMs) {
        _lastCheckMs = nowMs;
        _elapsedMs = 0;
    }

private:
    void reset() {
        _active = false;
        _lastCheckMs = 0;
        _elapsedMs = 0;
    }

    bool _active = false;
    uint32_t _lastCheckMs = 0;
    uint64_t _elapsedMs = 0;
};

#endif // CORE_ON_BATTERY_REMINDER_H
