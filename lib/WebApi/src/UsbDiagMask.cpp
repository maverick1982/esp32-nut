#include "UsbDiagMask.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace {

// A serial is searched in the raw data only with this many characters, so many of them
// different: "000001" would also match the status bits of an answer
const size_t SEARCH_MIN_LENGTH = 6;
const size_t SEARCH_MIN_DISTINCT = 3;

// Distance between two characters of a text in raw bytes
const size_t ASCII_STEP = 1;
const size_t UTF16LE_STEP = 2; // USB string descriptors

bool isMeaningful(const String& value) {
    for (size_t i = 0; i < value.length(); i++) {
        const char c = value.c_str()[i];
        if (isalnum((unsigned char)c) && c != '0') return true;
    }
    return false;
}

bool isSerialName(const String& name) {
    const char* dot = strrchr(name.c_str(), '.');
    String last(dot ? dot + 1 : name.c_str());
    last.toLowerCase();
    return strstr(last.c_str(), "serial") != nullptr;
}

bool isSearchable(const String& value) {
    if (value.length() < SEARCH_MIN_LENGTH) return false;
    size_t distinct = 0;
    for (const char* c = value.c_str(); *c; c++) {
        if (strchr(value.c_str(), *c) == c) distinct++; // first occurrence
    }
    return distinct >= SEARCH_MIN_DISTINCT;
}

uint8_t* bytesOf(String& s) { return s.length() > 0 ? reinterpret_cast<uint8_t*>(&s[0]) : nullptr; }

bool matchesAt(const uint8_t* data, size_t len, const String& serial, size_t step) {
    const size_t n = serial.length();
    if ((n - 1) * step >= len) return false;
    for (size_t i = 0; i < n; i++) {
        if (data[i * step] != (uint8_t)serial.c_str()[i]) return false;
        // The high byte of the character, unless the data ends before it
        if (step == UTF16LE_STEP && i * step + 1 < len && data[i * step + 1] != 0) return false;
    }
    return true;
}

void maskOccurrences(uint8_t* data, size_t len, const String& serial, size_t step) {
    for (size_t pos = 0; pos < len; pos++) {
        if (!matchesAt(data + pos, len - pos, serial, step)) continue;
        for (size_t i = 0; i < serial.length(); i++) data[pos + i * step] = 'X';
    }
}

/// The serial numbers found so far, as they were before the masking
class Serials {
public:
    void add(String value) {
        value.trim();
        if (isMeaningful(value) && isSearchable(value)) _values.push_back(value);
    }

    // The longer ones first: a serial may contain another one
    void sort() {
        std::sort(_values.begin(), _values.end(),
                  [](const String& a, const String& b) { return a.length() > b.length(); });
    }

    void maskIn(uint8_t* data, size_t len) const {
        for (const String& v : _values) {
            maskOccurrences(data, len, v, ASCII_STEP);
            maskOccurrences(data, len, v, UTF16LE_STEP);
        }
    }
    void maskIn(std::vector<uint8_t>& data) const { maskIn(data.data(), data.size()); }
    void maskIn(String& text) const { maskIn(bytesOf(text), text.length()); }

private:
    std::vector<String> _values;
};

void maskField(String& value, Serials& serials) {
    if (!isMeaningful(value)) return;
    serials.add(value);
    memset(bytesOf(value), 'X', value.length());
}

// "(12345679012345\r": the serial number of voltronic, without a fixed length
void maskQidAnswer(UsbDiagQxExchange& e, Serials& serials) {
    if (e.command != "QID\r") return;
    std::vector<uint8_t>& a = e.answer;
    const size_t begin = !a.empty() && a[0] == '(' ? 1 : 0;
    size_t end = begin;
    String payload;
    while (end < a.size() && a[end] != '\r' && a[end] != '\0') payload += (char)a[end++];
    // Refused, accepted, or the command echoed back
    if (payload == "NAK" || payload == "ACK" || payload == "QID") return;
    if (!isMeaningful(payload)) return;
    serials.add(payload);
    std::fill(a.begin() + begin, a.begin() + end, (uint8_t)'X');
}

} // namespace

void maskSerialNumbers(UsbDiagSnapshot& s) {
    Serials serials;
    maskField(s.serial_number, serials);
    maskField(s.serial.serial_number, serials);
    for (auto& p : s.ups_data) {
        if (isSerialName(p.key)) maskField(p.value, serials);
    }
    for (auto& e : s.qx.exchanges) maskQidAnswer(e, serials);
    serials.sort();

    serials.maskIn(s.manufacturer);
    serials.maskIn(s.product);
    for (auto& p : s.ups_data) serials.maskIn(p.value);
    for (auto& e : s.qx.exchanges) serials.maskIn(e.answer);
    serials.maskIn(s.qx.sf_answer);
    for (auto& r : s.reports) serials.maskIn(r.data);
}
