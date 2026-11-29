#ifndef CORE_UPDATE_SETTINGS_H
#define CORE_UPDATE_SETTINGS_H

#include <Arduino.h>

/**
 * "Check for updates when the Web UI opens" of Board Settings (US-155), in the NVS
 * namespace "update", key "auto" (the key of the old online update, so the saved value is
 * kept). The board never checks: the Web UI reads this setting with GET /api/update and,
 * when it is on, asks GitHub from the browser. No task, no network.
 */
class UpdateSettings {
public:
    // Reads the saved value; on by default
    void begin();
    bool autoCheck() const { return _auto; }
    // false when the value cannot be written (the value in RAM stays as it was)
    bool setAutoCheck(bool enabled);

private:
    bool _auto = true;
};

#endif // CORE_UPDATE_SETTINGS_H
