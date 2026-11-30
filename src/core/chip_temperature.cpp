#include "core/chip_temperature.h"

#include <math.h>
#include "core/app_logger.h"

#if CONFIG_IDF_TARGET_ESP32S3
#include "driver/temperature_sensor.h"
#include "esp_err.h"

namespace {
constexpr int kRangeMinCelsius = -10;
constexpr int kRangeMaxCelsius = 80;
}
#endif

bool ChipTemperature::begin() {
#if CONFIG_IDF_TARGET_ESP32S3
    temperature_sensor_handle_t sensor = nullptr;
    temperature_sensor_config_t config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(kRangeMinCelsius, kRangeMaxCelsius);
    esp_err_t err = temperature_sensor_install(&config, &sensor);
    if (err == ESP_OK) err = temperature_sensor_enable(sensor);
    if (err != ESP_OK) {
        AppLogger::log("WARN", "[DIAG] Chip temperature sensor unavailable: %s", esp_err_to_name(err));
        return false;
    }
    _sensor = sensor;
    _available = true;
    AppLogger::log("INFO", "[DIAG] Chip temperature sensor enabled (every %u s)",
                   (unsigned)(SAMPLE_INTERVAL_MS / 1000));
    return true;
#else
    return false;
#endif
}

void ChipTemperature::update(uint32_t now) {
#if CONFIG_IDF_TARGET_ESP32S3
    if (!_available || (!_sample_due && now - _last_sample_ms < SAMPLE_INTERVAL_MS)) return;
    _sample_due = false;
    _last_sample_ms = now;

    float celsius = NAN;
    esp_err_t err = temperature_sensor_get_celsius(static_cast<temperature_sensor_handle_t>(_sensor), &celsius);
    if (err != ESP_OK || !isfinite(celsius) || celsius < kRangeMinCelsius || celsius > kRangeMaxCelsius) {
        _reading.valid = false;
        if (!_read_error_reported) {
            if (err != ESP_OK) {
                AppLogger::log("WARN", "[DIAG] Chip temperature read failed: %s", esp_err_to_name(err));
            } else {
                AppLogger::log("WARN", "[DIAG] Chip temperature read returned an invalid value");
            }
            _read_error_reported = true;
        }
        return;
    }

    if (_read_error_reported) AppLogger::log("INFO", "[DIAG] Chip temperature sensor recovered");
    _read_error_reported = false;
    _reading = { true, celsius, now };
#else
    (void)now;
#endif
}
