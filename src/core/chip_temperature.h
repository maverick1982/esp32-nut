#ifndef CHIP_TEMPERATURE_H
#define CHIP_TEMPERATURE_H

#include <stdint.h>

struct ChipTemperatureReading {
    bool valid = false;
    float celsius = 0.0f;
    uint32_t sampled_at_ms = 0;
};

// Cached ESP32-S3 die temperature. The web server only reads the cache so a
// request can never contend with USB Host or perform a hardware conversion.
class ChipTemperature {
public:
    static constexpr uint32_t SAMPLE_INTERVAL_MS = 30000;

    bool begin();
    void update(uint32_t now);
    const ChipTemperatureReading& reading() const { return _reading; }

private:
    void* _sensor = nullptr;
    bool _available = false;
    bool _sample_due = true;
    bool _read_error_reported = false;
    uint32_t _last_sample_ms = 0;
    ChipTemperatureReading _reading;
};

#endif // CHIP_TEMPERATURE_H
