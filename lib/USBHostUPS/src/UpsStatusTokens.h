#ifndef UPS_STATUS_TOKENS_H
#define UPS_STATUS_TOKENS_H

#include <string.h>

/** @brief ups.status holds token as a whole word (never a part of another word). */
inline bool upsStatusHasToken(const char* status, const char* token) {
    if (!status || !token || !*token) return false;
    const size_t n = strlen(token);
    const char* p = status;
    while (*p) {
        while (*p == ' ') p++;
        const char* start = p;
        while (*p && *p != ' ') p++;
        if ((size_t)(p - start) == n && strncmp(start, token, n) == 0) return true;
    }
    return false;
}

#endif // UPS_STATUS_TOKENS_H
