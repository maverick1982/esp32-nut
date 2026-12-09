#include "core/ups_state_view.h"
#include "IUpsSource.h"
#include "NUTServer.h"

void UpsStateView::begin(const IUpsSource* ups, const NUTServer* server) {
    _ups = ups;
    _server = server;
}

// The rule of the NUT server, which answers DATA-STALE on the same condition: a UPS that
// drops off and comes back within the window of USBHostUPS (US-140) keeps its values, so a
// short USB glitch is not published as ups_connected false. Not connected at boot, waiting
// for the first full read or silent: stale
bool UpsStateView::available() const {
    return _ups && !_ups->isDataStale();
}

String UpsStateView::status() const {
    return _ups ? _ups->getUPSStatusString() : String();
}

void UpsStateView::vars(std::vector<MqttStateValue>& out) const {
    out.clear();
    if (!_server) return;
    std::vector<NutVarEntry> entries;
    _server->listVars(entries);
    out.reserve(entries.size());
    for (const NutVarEntry& e : entries) out.push_back({ e.name, e.value, e.number });
}
