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

#include "QxProbe.h"
#include <stdio.h>
#include <string.h>

QxProber::QxProber(IQxTransport& transport, const QxSubdriver* const* list, QxLogFn log, void* logCtx,
                   QxClockFn clock, void* clockCtx)
    : _transport(transport), _list(list), _log(log), _logCtx(logCtx), _clock(clock), _clockCtx(clockCtx) {
    _protocol[0] = '\0';
    restart();
}

void QxProber::configure(const char* protocol, const QxOptions& options) {
    snprintf(_protocol, sizeof(_protocol), "%s", protocol ? protocol : "");
    _options = options;
    restart();
}

void QxProber::restart() {
    // The engine, if any, is kept: step() resets it on the first protocol it tries
    _claimed = nullptr;
    _index = nextAccepted(0);
    _tries = 0;
    _pauseMs = 0;
    _pauseStarted = false;
    _failedCycles = 0;
    _retryDelayMs = 0;
    _nextProbeAtMs = 0;
    _backoff = false;
    _notSupportedLogged = false;
    _cycleStarted = false;
    _cycleOpen = false;
}

// "If protocol is set in ups.conf, use it" (nutdrv_qx.c:4329-4345)
bool QxProber::accepted(const QxSubdriver& sub) const {
    return _protocol[0] == '\0' || qxProtocolMatches(sub, _protocol);
}

int QxProber::nextAccepted(int from) const {
    if (!_list) return -1;
    for (int i = from; _list[i] != nullptr; i++) {
        if (accepted(*_list[i])) return i;
    }
    return -1;
}

const QxSubdriver* QxProber::trying() const {
    if (_claimed || _backoff || _index < 0) return nullptr;
    return _list[_index];
}

void QxProber::log(const char* level, const char* text) const {
    if (_log) _log(_logCtx, level, text);
}

QxProber::Step QxProber::step(UPSData& data, uint32_t nowMs) {
    if (_claimed) return Step::Idle;

    if (_backoff) {
        if ((int32_t)(nowMs - _nextProbeAtMs) < 0) return Step::Waiting;
        // Back-off over: a new cycle from the first protocol
        _backoff = false;
        _index = nextAccepted(0);
        _tries = 0;
    }

    // A claim pause: it starts at this first step after the claim, and the attempt goes on
    // once it is over (the usleep() of the claim upstream)
    bool resumed = false;
    if (_pauseMs != 0) {
        if (!_pauseStarted) {
            _pauseStarted = true;
            _resumeAtMs = nowMs + _pauseMs;
        }
        if ((int32_t)(nowMs - _resumeAtMs) < 0) {
            if (_cycleOpen) _cycleLastMs = nowMs;
            return Step::Paused;
        }
        _pauseMs = 0;
        _pauseStarted = false;
        resumed = true;
    }

    // No protocol of the list is accepted (forced protocol not ported)
    if (_index < 0) return endCycle(nowMs);

    const QxSubdriver* sub = _list[_index];
    // A fresh engine state for each protocol, kept for its QX_MAXTRIES attempts as the
    // global table of the upstream subdriver. One engine is allocated per attach and reset
    // for the next protocols, so a probing cycle does not allocate and free ~4 KB per
    // protocol on the heap of the board. A resumed claim keeps the state of its attempt.
    if (_tries == 0 && !resumed) {
        if (_engine) _engine->reset(*sub, _options);
        else _engine.reset(new QxEngine(*sub, _transport, _options));
        _engine->setLog(_log, _logCtx);
    }

    // Statistics of the cycle: a new one opens at its first attempt
    if (!_cycleOpen) {
        _cycleOpen = true;
        _cycleStarted = true;
        _cycleStartMs = nowMs;
        memset(_statTries, 0, sizeof(_statTries));
        memset(_statPauses, 0, sizeof(_statPauses));
    }
    const bool counted = (size_t)_index < STATS_MAX;
    if (counted && !resumed && _statTries[_index] < UINT8_MAX) _statTries[_index]++;

    // "Give every subdriver some tries" (nutdrv_qx.c:4347-4362), one per step
    const uint32_t claimStartMs = clockMs();
    _engine->setClaimResumed(resumed);
    const bool ok = _engine->claim(data);
    _engine->setClaimResumed(false);
    // The attempt ends after its commands: the time of the step plus the length of the claim
    _cycleLastMs = nowMs + (clockMs() - claimStartMs);
    if (ok) {
        _claimed = sub;
        _cycleOpen = false;
        char line[96];
        snprintf(line, sizeof(line), "[Q*] Using protocol: %s", sub->name);
        log("INFO", line);
        logDetection();
        return Step::Claimed;
    }

    // The claim paused: the same attempt goes on after the pause (once per attempt, as the
    // single usleep() of the claim upstream)
    if (!resumed && _engine->claimPauseMs() != 0) {
        _pauseMs = _engine->claimPauseMs();
        _pauseStarted = false;
        if (counted && _statPauses[_index] < UINT8_MAX) _statPauses[_index]++;
        return Step::Probing;
    }

    if (++_tries < QX_MAXTRIES) return Step::Probing;

    // Tries over: next protocol (the engine is reset on its first attempt)
    _tries = 0;
    _index = nextAccepted(_index + 1);
    if (_index >= 0) return Step::Probing;
    return endCycle(nowMs);
}

// upslogx(LOG_ERR, "Device not supported!") (nutdrv_qx.c:4366), here followed by a back-off
// instead of fatalx()
QxProber::Step QxProber::endCycle(uint32_t nowMs) {
    // The engine stays allocated through the back-off: the next cycle reuses it
    _tries = 0;
    _cycleOpen = false;
    if (_failedCycles < UINT16_MAX) _failedCycles++;
    if (_retryDelayMs == 0) {
        _retryDelayMs = FIRST_RETRY_MS;
    } else {
        _retryDelayMs = _retryDelayMs >= MAX_RETRY_MS / 2 ? MAX_RETRY_MS : _retryDelayMs * 2;
    }
    _nextProbeAtMs = nowMs + _retryDelayMs;
    _backoff = true;

    if (!_notSupportedLogged) {
        _notSupportedLogged = true;
        char line[128];
        if (_protocol[0] == '\0') {
            snprintf(line, sizeof(line),
                     "[Q*] Device not supported! No protocol claimed the UPS, next probe in %u s",
                     (unsigned)(_retryDelayMs / 1000));
        } else {
            snprintf(line, sizeof(line),
                     "[Q*] Device not supported! Protocol %s did not claim the UPS, next probe in %u s",
                     _protocol, (unsigned)(_retryDelayMs / 1000));
        }
        log("ERROR", line);
    }
    return Step::NotSupported;
}

size_t QxProber::attemptStats(AttemptStat* out, size_t max) const {
    size_t n = 0;
    if (!_cycleStarted || !_list) return 0;
    for (size_t i = 0; i < STATS_MAX && _list[i] != nullptr; i++) {
        if (_statTries[i] == 0) continue;
        if (out && n < max) out[n] = AttemptStat{ _list[i]->name, _statTries[i], _statPauses[i] };
        n++;
    }
    return n;
}

void QxProber::logDetection() const {
    AttemptStat st[STATS_MAX];
    const size_t n = attemptStats(st, STATS_MAX);
    char line[256];
    const uint32_t ms = detectionMs();
    int o = snprintf(line, sizeof(line), "[Q*] Protocol found in %u.%u s, tries:", (unsigned)(ms / 1000),
                     (unsigned)(ms % 1000 / 100));
    for (size_t i = 0; i < n && o > 0 && (size_t)o < sizeof(line); i++) {
        o += snprintf(line + o, sizeof(line) - o, "%s %s %u", i ? "," : "", st[i].protocol, (unsigned)st[i].tries);
        if (st[i].pauses && (size_t)o < sizeof(line)) {
            o += snprintf(line + o, sizeof(line) - o, " (%u pause%s)", (unsigned)st[i].pauses,
                          st[i].pauses == 1 ? "" : "s");
        }
    }
    log("INFO", line);
}

std::unique_ptr<QxEngine> QxProber::takeEngine() {
    if (!_claimed) return nullptr;
    return std::move(_engine);
}
