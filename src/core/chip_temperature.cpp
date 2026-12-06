#include "core/chip_temperature.h"

#include "core/app_logger.h"

#if CONFIG_IDF_TARGET_ESP32S3
#include "driver/temperature_sensor.h"
#include "esp_err.h"

bool ChipTemperature::begin() {
    temperature_sensor_handle_t sensor = nullptr;
    temperature_sensor_config_t config =
        TEMPERATURE_SENSOR_CONFIG_DEFAULT(CHIP_TEMP_RANGE_MIN_C, CHIP_TEMP_RANGE_MAX_C);
    esp_err_t err = temperature_sensor_install(&config, &sensor);
    if (err == ESP_OK) err = temperature_sensor_enable(sensor);
    if (err != ESP_OK) {
        AppLogger::log("WARN", "[DIAG] Chip temperature sensor unavailable: %s", esp_err_to_name(err));
        return false;
    }
    _sensor = sensor;
    AppLogger::log("INFO", "[DIAG] Chip temperature sensor enabled (every %u s)",
                   (unsigned)(ChipTempSampler::INTERVAL_MS / 1000));
    return true;
}

void ChipTemperature::update(uint32_t now) {
    if (!_sensor || !_sampler.due(now)) return;
    float celsius = 0.0f;
    const esp_err_t err =
        temperature_sensor_get_celsius(static_cast<temperature_sensor_handle_t>(_sensor), &celsius);
    switch (_sampler.record(now, err == ESP_OK, celsius)) {
    case ChipTempSampler::Event::FAILED:
        if (err != ESP_OK) {
            AppLogger::log("WARN", "[DIAG] Chip temperature read failed: %s", esp_err_to_name(err));
        } else {
            AppLogger::log("WARN", "[DIAG] Chip temperature read returned an invalid value");
        }
        break;
    case ChipTempSampler::Event::RECOVERED:
        AppLogger::log("INFO", "[DIAG] Chip temperature sensor recovered");
        break;
    case ChipTempSampler::Event::NONE:
        break;
    }
}

#else

bool ChipTemperature::begin() { return false; }
void ChipTemperature::update(uint32_t) {}

#endif
