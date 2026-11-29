#include "ReleaseInfo.h"

String releaseAssetName(const String& tag, const char* suffix) {
    if (!suffix || tag.length() == 0) return String("");
    return String("esp32-nut-") + tag + suffix + "-ota.bin";
}
