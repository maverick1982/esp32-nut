/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * drivers/nutdrv_qx.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *                 2016 Eaton
 *   Based on:
 *    usbhid-ups.c - Copyright (C)
 *      2003-2012 Arnaud Quette <arnaud.quette@gmail.com>
 *      2005      John Stamp <kinsayder@hotmail.com>
 *      2005-2006 Peter Selinger <selinger@users.sourceforge.net>
 *      2007-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *    blazer.c - Copyright (C)
 *      2008-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *      2012      Arnaud Quette <ArnaudQuette@Eaton.com>
 *    blazer_ser.c - Copyright (C)
 *      2008      Arjen de Korte <adkorte-guest@alioth.debian.org>
 *    blazer_usb.c - Copyright (C)
 *      2003-2009 Arjen de Korte <adkorte-guest@alioth.debian.org>
 *      2011-2012 Arnaud Quette <arnaud.quette@free.fr>
 *    Masterguard additions
 *      2020-2021 Edgar Fuß, Mathematisches Institut der Universität Bonn <ef@math.uni-bonn.de>
 *    Armac (Richcomm-variant) additions
 *      2021      Tomasz Fortuna <bla@thera.be>
 */

#ifndef QX_PROBE_H
#define QX_PROBE_H

#include <stddef.h>
#include <stdint.h>
#include <memory>
#include "QxTypes.h"
#include "QxEngine.h"
#include "QxProtocols.h"
#include "IQxTransport.h"
#include "UPSData.h"

/**
 * @brief Detection of the Q* protocol (ADR 0013, section 4): subdriver_matcher() of
 * nut_repo/drivers/nutdrv_qx.c:4321-4373, split into steps.
 *
 * The protocols of the list are tried in its order (subdriver_list[]), each up to
 * QX_MAXTRIES times with its own claim(), as upstream; with a forced protocol (the protocol
 * of ups.conf) only the matching one is tried. Unlike upstream, step() makes at most one
 * claim attempt (1-2 Q* commands), so the poll task stays responsive, and a cycle without a
 * claim is not fatal: "Device not supported!" is logged once per restart() and a new cycle
 * starts after a back-off (30 s, doubled up to 10 minutes), never in a tight loop.
 *
 * A claim that sleeps upstream (voltronic_claim(): 5 s before asking a silent UPS again)
 * asks for a pause instead (QxEngine::pauseClaim()): the steps of the pause send nothing
 * (Step::Paused), then the same attempt goes on (QxEngine::claimResumed()). The pause starts
 * at the first step after the claim, so it follows the end of the claim's last command as
 * the sleep does upstream, and it is not counted as an attempt.
 *
 * Memory: one QxEngine (~4 KB) is allocated at the first attempt after construction or
 * after takeEngine(), then reset for every other protocol and cycle (QxEngine::reset()).
 *
 * Pure logic: no USB, no lock. The caller (QxDriver in the poll task, US-136) passes the time
 * of each step, the log sink and a clock for the length of the claim attempts (detection
 * statistics only); it runs step() on its shadow data, so no lock is held across the
 * transfer, and publishes the data under the host lock afterwards.
 */
class QxProber {
public:
    static const uint32_t FIRST_RETRY_MS = 30000; // first new probe after 30 s
    static const uint32_t MAX_RETRY_MS = 600000;  // doubled up to 10 minutes

    enum class Step : uint8_t {
        Probing,      // one claim attempt done and failed, more attempts in this cycle
        Claimed,      // the claim of this step succeeded: engine ready
        NotSupported, // the last attempt of the cycle failed (or none was possible): back-off scheduled
        Waiting,      // back-off running, nothing sent
        Paused,       // the current attempt paused its claim (QxEngine::pauseClaim()), nothing sent
        Idle          // already claimed earlier, nothing sent
    };

    // Without a clock the length of a claim attempt counts as 0 in detectionMs()
    QxProber(IQxTransport& transport, const QxSubdriver* const* list = QX_SUBDRIVER_LIST,
             QxLogFn log = nullptr, void* logCtx = nullptr, QxClockFn clock = nullptr,
             void* clockCtx = nullptr);

    /**
     * @brief Sets the forced protocol and the options, then restart().
     * @param protocol nullptr or "" for the automatic detection, otherwise the ups.conf name
     *                 (copied, at most PROTOCOL_MAX - 1 characters)
     */
    void configure(const char* protocol, const QxOptions& options);

    // New attach: first protocol, first try, back-off, pause and "not supported" line reset
    void restart();

    // At most one claim attempt; the claims write into data as upstream (input.voltage,
    // ups.firmware)
    Step step(UPSData& data, uint32_t nowMs);

    // The engine of the claimed protocol: claim() already run, initUps() NOT yet (the caller
    // runs initUps/initInfo as upsdrv_initups()/upsdrv_initinfo() do after the matcher).
    // nullptr before Claimed or once taken.
    std::unique_ptr<QxEngine> takeEngine();

    // --- Diagnostics (US-136 export) and tests ---------------------------------------
    const QxSubdriver* claimed() const { return _claimed; }
    // Protocol of the next attempt; nullptr while claimed or in back-off
    const QxSubdriver* trying() const;
    // Attempts already made on trying(), 0..QX_MAXTRIES-1
    int tryCount() const { return _tries; }
    // Full cycles without a claim since restart()
    uint16_t failedCycles() const { return _failedCycles; }
    // Delay of the running back-off, 0 if none since restart()
    uint32_t retryDelayMs() const { return _retryDelayMs; }
    uint32_t nextProbeAtMs() const { return _nextProbeAtMs; }
    bool backingOff() const { return _backoff; }
    // A claim pause is running or about to start
    bool paused() const { return _pauseMs != 0; }

    // The detection cycle in progress, or the last one (claimed or not supported): from its
    // first attempt to the end of the attempt that claimed or ended it, or to the last step
    // while it runs. 0 before the first attempt. The end of an attempt is the time of its step
    // plus the length of its claim on the clock (0 without one)
    uint32_t detectionMs() const { return _cycleStarted ? _cycleLastMs - _cycleStartMs : 0; }
    struct AttemptStat {
        const char* protocol; // name of the QxSubdriver
        uint8_t tries;        // attempts made in the cycle (at most QX_MAXTRIES)
        uint8_t pauses;       // claim pauses among them
    };
    // The protocols tried in that cycle, in the order of the list: up to max written into out,
    // returns how many there are
    size_t attemptStats(AttemptStat* out, size_t max) const;
    static const size_t STATS_MAX = 16; // protocols of the list counted
    // "" when automatic
    const char* protocol() const { return _protocol; }

    static const size_t PROTOCOL_MAX = 32;

private:
    bool accepted(const QxSubdriver& sub) const;
    // Index of the first accepted protocol from index from, or -1
    int nextAccepted(int from) const;
    Step endCycle(uint32_t nowMs);
    void log(const char* level, const char* text) const;
    uint32_t clockMs() const { return _clock ? _clock(_clockCtx) : 0; }
    // "[Q*] Protocol found in 16.2 s, tries: Voltronic 0.15 3 (3 pauses), Mustek 0.08 1"
    void logDetection() const;

    IQxTransport& _transport;
    const QxSubdriver* const* _list;
    QxLogFn _log;
    void* _logCtx;
    QxClockFn _clock;
    void* _clockCtx;
    QxOptions _options;
    char _protocol[PROTOCOL_MAX];

    int _index = -1; // current protocol in _list, -1 when none is accepted
    int _tries = 0;
    std::unique_ptr<QxEngine> _engine;
    // Claim pause (QxEngine::pauseClaim()): its length, 0 when none; started at the first
    // step after the claim
    uint32_t _pauseMs = 0;
    bool _pauseStarted = false;
    uint32_t _resumeAtMs = 0;
    const QxSubdriver* _claimed = nullptr;
    uint16_t _failedCycles = 0;
    uint32_t _retryDelayMs = 0;
    uint32_t _nextProbeAtMs = 0;
    bool _backoff = false;
    bool _notSupportedLogged = false;
    // Detection statistics (export and System Log): the cycle opens at its first attempt and
    // closes at the claim or at endCycle(); the next attempt after a close opens a new one
    bool _cycleStarted = false;
    bool _cycleOpen = false;
    uint32_t _cycleStartMs = 0;
    uint32_t _cycleLastMs = 0;
    uint8_t _statTries[STATS_MAX] = {0};
    uint8_t _statPauses[STATS_MAX] = {0};
};

#endif // QX_PROBE_H
