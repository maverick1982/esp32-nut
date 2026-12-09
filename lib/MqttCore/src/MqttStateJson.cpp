#include "MqttStateJson.h"
#include "MqttJsonWriter.h"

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

size_t formatMqttStateJson(const MqttStateValue* vars, size_t n, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    MqttJsonWriter w(out, cap);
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
