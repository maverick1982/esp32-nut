#ifndef CORE_LED_SETTINGS_STORE_H
#define CORE_LED_SETTINGS_STORE_H

#include "LedPolicy.h"

/**
 * Customization of the status LED (colour and pattern of each state, battery thresholds,
 * night mode), kept in the NVS namespace "led" as one blob: LedPolicy.h defines its layout
 * and version. load() gives the defaults when nothing is saved or the blob is not valid
 * (wrong size or version), and sanitizes the values it reads.
 */
class LedSettingsStore {
public:
    LedSettings load();
    bool save(const LedSettings& settings);
};

#endif // CORE_LED_SETTINGS_STORE_H
