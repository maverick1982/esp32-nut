#include "LogRecordJson.h"
#include <stdio.h>
#include <string.h>

// Escape of one message byte into esc (at most 6 bytes + terminator); returns its length
static size_t escapeChar(unsigned char c, char esc[8]) {
    switch (c) {
    case '"': return (size_t)snprintf(esc, 8, "\\\"");
    case '\\': return (size_t)snprintf(esc, 8, "\\\\");
    case '\n': return (size_t)snprintf(esc, 8, "\\n");
    case '\r': return (size_t)snprintf(esc, 8, "\\r");
    case '\t': return (size_t)snprintf(esc, 8, "\\t");
    default: break;
    }
    if (c < 0x20) return (size_t)snprintf(esc, 8, "\\u%04x", c);
    esc[0] = (char)c;
    esc[1] = '\0';
    return 1;
}

size_t formatLogRecordJson(char* out, size_t len, const LogRecord& record, const char* board_time) {
    if (!out || len == 0) return 0;
    char head[96];
    int n;
    if (record.id != 0) {
        n = snprintf(head, sizeof(head), "{\"id\":%lu,\"time\":%lu,\"level\":\"%s\",\"msg\":\"",
                     (unsigned long)record.id, (unsigned long)record.uptime_ms, logLevelName(record.level));
    } else {
        n = snprintf(head, sizeof(head), "{\"time\":%lu,\"level\":\"%s\",\"msg\":\"", (unsigned long)record.uptime_ms,
                     logLevelName(record.level));
    }
    char tail[64];
    int t = board_time ? snprintf(tail, sizeof(tail), "\",\"board_time\":\"%s\"}", board_time)
                       : snprintf(tail, sizeof(tail), "\"}");
    if (n <= 0 || t <= 0 || (size_t)n >= sizeof(head) || (size_t)t >= sizeof(tail)) return 0;
    if ((size_t)(n + t) + 1 > len) {
        out[0] = '\0';
        return 0;
    }

    memcpy(out, head, (size_t)n);
    size_t pos = (size_t)n;
    char esc[8];
    for (const char* p = record.msg; *p; p++) {
        size_t e = escapeChar((unsigned char)*p, esc);
        // Room for this escape, the closing fields and the terminator, or the message stops here
        if (pos + e + (size_t)t + 1 > len) break;
        memcpy(out + pos, esc, e);
        pos += e;
    }
    memcpy(out + pos, tail, (size_t)t);
    pos += (size_t)t;
    out[pos] = '\0';
    return pos;
}
