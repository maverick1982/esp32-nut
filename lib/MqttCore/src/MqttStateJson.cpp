#include "MqttStateJson.h"
#include <string.h>
#include <stdio.h>

static bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

bool mqttJsonNumber(const char* p) {
    if (!p) return false;
    if (*p == '-') p++;
    if (*p == '0') {
        p++;
    } else if (*p >= '1' && *p <= '9') {
        while (isDigit(*p)) p++;
    } else {
        return false;
    }
    if (*p == '.') {
        p++;
        if (!isDigit(*p)) return false;
        while (isDigit(*p)) p++;
    }
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '+' || *p == '-') p++;
        if (!isDigit(*p)) return false;
        while (isDigit(*p)) p++;
    }
    return *p == '\0';
}

// Appends while the room lasts; ok turns false at the first byte that does not fit, so the
// caller drops the whole object. The escapes are those of LogRecordJson.cpp (LogCore), which
// MqttCore does not depend on
class JsonWriter {
public:
    JsonWriter(char* out, size_t cap) : _out(out), _cap(cap), _pos(0), _ok(true) {}

    void raw(const char* s, size_t len) {
        if (!_ok) return;
        // One byte stays for the terminator
        if (_pos + len + 1 > _cap) {
            _ok = false;
            return;
        }
        memcpy(_out + _pos, s, len);
        _pos += len;
    }
    void raw(const char* s) { raw(s, strlen(s)); }

    void quoted(const char* s) {
        raw("\"", 1);
        for (const char* p = s; *p; p++) {
            const unsigned char c = (unsigned char)*p;
            switch (c) {
            case '"': raw("\\\"", 2); break;
            case '\\': raw("\\\\", 2); break;
            case '\n': raw("\\n", 2); break;
            case '\r': raw("\\r", 2); break;
            case '\t': raw("\\t", 2); break;
            default:
                if (c < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", c);
                    raw(esc, 6);
                } else {
                    raw(p, 1);
                }
            }
        }
        raw("\"", 1);
    }

    size_t finish() {
        if (!_ok) {
            _out[0] = '\0';
            return 0;
        }
        _out[_pos] = '\0';
        return _pos;
    }

private:
    char* _out;
    size_t _cap;
    size_t _pos;
    bool _ok;
};

size_t formatMqttStateJson(const MqttStateValue* vars, size_t n, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    JsonWriter w(out, cap);
    w.raw("{", 1);
    bool first = true;
    for (size_t i = 0; i < n; i++) {
        const MqttStateValue& v = vars[i];
        if (v.name.startsWith("ups.status.")) continue;
        if (!first) w.raw(",", 1);
        first = false;
        w.quoted(v.name.c_str());
        w.raw(":", 1);
        if (v.number && mqttJsonNumber(v.value.c_str())) {
            w.raw(v.value.c_str());
        } else {
            w.quoted(v.value.c_str());
        }
    }
    w.raw("}", 1);
    return w.finish();
}
