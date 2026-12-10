#ifndef ENUM_STAGE_GAP_H
#define ENUM_STAGE_GAP_H

#include <stdint.h>

/**
 * @brief Pause of the USB Host library task after a pass that handled events (issue #36).
 *
 * The Powercom SPD-750U answers the full configuration descriptor with no data when it comes
 * right after the short one, and fails the enumeration again and again, for minutes. Same
 * symptom as espressif/esp-idf#17918, fixed there by 10-15 ms between the enumeration stages.
 * usb_host_lib_handle_events() returns while the control transfer of the next stage is in
 * flight, so the pause gives the device that time before the request after it (20 ms minus
 * the transfer itself). An idle wait returns ESP_ERR_TIMEOUT and gets no pause.
 *
 * Issue #202: the completion of every control transfer of a claimed UPS passes through the same
 * task, so the pause added ~20 ms to each one and broke the lock-step string requests of the
 * Hunnox UPS (answers with all fields at zero, then a failed link). With a UPS claimed the
 * enumeration is over: no pause.
 */
static const uint32_t ENUM_STAGE_GAP_MS = 20;

inline uint32_t enumStageGapMs(bool upsClaimed) {
    return upsClaimed ? 0 : ENUM_STAGE_GAP_MS;
}

#endif // ENUM_STAGE_GAP_H
