#ifndef LOG_SINCE_H
#define LOG_SINCE_H

#include <stdint.h>

/**
 * @brief Lines of GET /api/logs after the last id the page has seen (US-128).
 *
 * The System Log page asks for /api/logs?after=<id> and gets only the newer lines of the
 * buffer; without the parameter, or with an invalid one, it gets the whole buffer as before.
 */

// Decimal digits only, up to UINT32_MAX; out changes only on success
inline bool parseLogsAfter(const char* s, uint32_t& out) {
    if (!s || !*s) return false;
    uint64_t v = 0;
    for (const char* p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + (uint64_t)(*p - '0');
        if (v > UINT32_MAX) return false;
    }
    out = (uint32_t)v;
    return true;
}

// An after not below next_id comes from a previous boot (ids start again from 1 at every
// restart, issue #60): the client gets the whole buffer
inline bool logRowWanted(uint32_t id, uint32_t after, uint32_t next_id) {
    return after >= next_id || id > after;
}

#endif // LOG_SINCE_H
