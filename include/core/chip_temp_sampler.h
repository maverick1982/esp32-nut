#ifndef CHIP_TEMP_SAMPLER_H
#define CHIP_TEMP_SAMPLER_H

#include <math.h>
#include <stdint.h>

// Range the temperature sensor driver is configured for; a value outside it is a failed read
#define CHIP_TEMP_RANGE_MIN_C (-10)
#define CHIP_TEMP_RANGE_MAX_C 80

struct ChipTemperatureReading {
    bool valid = false;
    float celsius = 0.0f;
};

/**
 * When to read the chip temperature sensor and what to keep of a read (PR #177).
 *
 * - The first read is due at once, then one every INTERVAL_MS, failed or not.
 * - A failed read clears the value: the web server never shows an old temperature.
 * - record() reports the first failed read and the first good read after it, so the
 *   caller logs each change once.
 * - Unsigned arithmetic: correct across the millis() wraparound.
 *
 * Pure logic, covered by the native tests (test_chip_temp_sampler); ChipTemperature
 * reads the sensor.
 */
class ChipTempSampler {
public:
    static constexpr uint32_t INTERVAL_MS = 30000;

    enum class Event { NONE, FAILED, RECOVERED };

    bool due(uint32_t now) const {
        return !_sampled || now - _last_ms >= INTERVAL_MS;
    }

    Event record(uint32_t now, bool read_ok, float celsius) {
        _sampled = true;
        _last_ms = now;
        const bool ok = read_ok && isfinite(celsius) &&
                        celsius >= CHIP_TEMP_RANGE_MIN_C && celsius <= CHIP_TEMP_RANGE_MAX_C;
        if (!ok) {
            _reading.valid = false;
            if (_failing) return Event::NONE;
            _failing = true;
            return Event::FAILED;
        }
        _reading = {true, celsius};
        if (!_failing) return Event::NONE;
        _failing = false;
        return Event::RECOVERED;
    }

    const ChipTemperatureReading& reading() const { return _reading; }

private:
    bool _sampled = false;
    bool _failing = false;
    uint32_t _last_ms = 0;
    ChipTemperatureReading _reading;
};

#endif // CHIP_TEMP_SAMPLER_H
