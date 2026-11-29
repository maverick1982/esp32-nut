#ifndef RELEASE_INFO_H
#define RELEASE_INFO_H

#include <Arduino.h>

// "esp32-nut-<tag><suffix>-ota.bin"; empty when suffix is null. With tag "{tag}" it is the
// template the Web UI fills with the tag of the latest release (US-155)
String releaseAssetName(const String& tag, const char* suffix);

#endif // RELEASE_INFO_H
