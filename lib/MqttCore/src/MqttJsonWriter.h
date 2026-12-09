#ifndef MQTT_JSON_WRITER_H
#define MQTT_JSON_WRITER_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/**
 * @brief Writes a JSON payload into a caller's buffer (US-169, US-170). Pure logic.
 *
 * Appends while the room lasts; ok turns false at the first byte that does not fit, and
 * finish() then returns 0 with an empty buffer, so the caller drops the whole payload and
 * never publishes a truncated one. The escapes are those of LogRecordJson.cpp (LogCore),
 * which MqttCore does not depend on.
 */
class MqttJsonWriter {
public:
    MqttJsonWriter(char* out, size_t cap) : _out(out), _cap(cap), _pos(0), _ok(true) {}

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

#endif  // MQTT_JSON_WRITER_H
