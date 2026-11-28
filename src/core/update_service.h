#ifndef CORE_UPDATE_SERVICE_H
#define CORE_UPDATE_SERVICE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include "ReleaseInfo.h"
#include "UpdateJob.h"
#include "UpdateSchedule.h"
#include "UpdateStatus.h"

class AppNetworkManager;

// Checks GitHub for a newer release daily or on request, and installs this build's
// release firmware from GitHub. loop() decides what to do; a check or an install runs
// in a task that exists only for that job (US-150).
class UpdateService {
public:
    enum class Request : uint8_t { Accepted, Busy, TooSoon, NotInstallable };

    void begin(const AppNetworkManager* network);
    // From the main loop: starts the task when a check or an install is due
    void loop(uint32_t now);

    UpdateStatus status() const;
    bool busy() const;

    Request requestCheck();
    Request requestInstall();
    bool setAutoCheck(bool enabled);
    // true once after a successful install
    bool takeRestartRequest();

private:
    static void taskEntry(void* arg);
    bool networkUp() const;
    void check(bool manual);
    void finishCheck(bool manual, bool ok, const ReleaseInfo& info, const String& error);
    void postponeAutoCheck(const char* reason);
    void install();
    void setPhase(UpdatePhase phase, const String& error = String(), uint8_t progress = 0);
    void failInstall(const String& error);

    const AppNetworkManager* _network = nullptr;
    TaskHandle_t _task = nullptr;  // only while a job runs, under _mutex
    UpdateJob _job = UpdateJob::None;
    uint32_t _last_loop = 0;

    mutable std::mutex _mutex;
    UpdateStatus _status;
    UpdateSchedule _schedule;
    ReleaseAsset _asset;
    uint32_t _checked_at = 0;
    bool _want_check = false;
    bool _want_install = false;
    bool _restart_request = false;
    String _logged_latest;
    bool _check_failing = false;
};

#endif // CORE_UPDATE_SERVICE_H
