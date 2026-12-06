#ifndef CHIP_TEMPERATURE_H
#define CHIP_TEMPERATURE_H

#include <stdint.h>
#include "core/chip_temp_sampler.h"

// Internal temperature sensor of the chip, read from loop() every 30 s (ChipTempSampler).
// The web server only reads the cached value, so a request never waits for a conversion.
class ChipTemperature {
public:
    bool begin();
    void update(uint32_t now);
    const ChipTemperatureReading& reading() const { return _sampler.reading(); }

private:
    void* _sensor = nullptr; // temperature_sensor_handle_t, null when the sensor is missing
    ChipTempSampler _sampler;
};

#endif // CHIP_TEMPERATURE_H
