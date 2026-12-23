#ifndef WEB_API_JSON_H
#define WEB_API_JSON_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "IUpsSource.h"
#include "board/board_settings.h"
#include "board/eth_spi_settings.h"
#include "core/auto_shutdown.h"
#include "core/task_stacks.h"
#include "core/mem_diag_data.h"
#include "NetLinkInfo.h"
#include "StaticIp.h"
#include "NutOverrides.h"
#include "NUTServer.h"
#include "SyslogSettings.h"
#include "SyslogStatus.h"
#include "MqttLogSettings.h"
#include "MqttSettings.h"
#include "MqttStatus.h"
#include "MqttStateSettings.h"
#include "MqttDiscoverySettings.h"
#include "TimeSettings.h"
#include "TimeStatus.h"
#include "NtpSource.h"
#include "DiagReadStatus.h"

// State of the network time for GET /api/time (US-117), already formatted by the handler
// so that the native tests do not need a clock. local, abbr, utc and since_sync_s only
// when has_time
struct TimeStatusView {
    TimeState state;
    bool has_time;
    String local;  // "2026-11-05 09:12:03", time zone of the settings
    String abbr;   // "CET"
    String utc;    // "2026-11-05T08:12:03Z"
    uint32_t since_sync_s;
    // US-145: server in use and where it comes from, state of the DHCP option, DHCP
    // server ("" without)
    String server;
    NtpOrigin origin;
    DhcpNtpState dhcp;
    String dhcp_server;
};

// MQTT output of Remote logging for GET /api/logging (US-168): its settings, whether the
// broker of the MQTT tab is set, the log topic, the connection state and the line counters
struct MqttLogView {
    MqttLogSettings settings;
    bool broker_configured;
    String topic;
    MqttState state;
    // Last connection error ("" when there is none), from MqttStatus
    String error;
    LogOutputStats stats;
};

// The UPS state of the MQTT tab for GET /api/mqtt (US-169): the saved settings and what the
// publisher last did
struct MqttStateView {
    MqttStateSettings settings;
    bool ups_available;  // the board has values to publish now
    String status;       // last status published, empty when none
    uint16_t vars;       // variables of the last state published
    bool has_last;       // a state was published since boot
    uint32_t last_s;     // seconds since then
    MqttDiscoverySettings discovery;  // Home Assistant discovery, saved settings (US-170)
};

// The bound Q* driver for GET /api/board (US-138): detected is the claimed protocol
// ("Megatec 0.10"), "" before a claim
struct BoardQxInfo {
    const char* detected;
};

// What the GPIO of the status LED depends on (US-180): the profile as compiled, not the one
// in use, and the W5500 settings, because an enabled module can hold the pin
struct BoardLedPinInfo {
    const BoardConfig& profile;
    const EthSpiSettings& eth_spi;
};

class WebApiJson {
public:
    // Lunghezza massima del body di POST /api/ups/command, /api/ups/variable e
    // /api/ups/variable/reset
    static constexpr size_t MAX_COMMAND_BODY_LENGTH = 256;

    // Valori dell'UPS per la pagina UPS Telemetry. US-144: con UPS connesso e override
    // della pagina NUT Server aggiunge "_overrides": {"<riga>": {key, value, description,
    // added}}, cioè cosa vedono i client NUT per quella riga. key è la chiave salvata;
    // added è true per le variabili che l'UPS non riporta (riga = chiave salvata).
    // Un override di ups.mfr/model/serial vale anche per la riga device.* che UPSData ha
    // già, salvo un override proprio dell'alias. Assente con UPS scollegato o senza override.
    // US-146: quando ups.realpower è una stima della scheda aggiunge "_realpower_estimate":
    // {source: "custom"|"ups", key: "ups.realpower.nominal"|"ups.power.nominal", nominal,
    // unit: "W"|"VA", factor: 1|0.6}. Assente con potenza misurata o calcolata dal driver,
    // senza stima o con UPS scollegato
    static String generateUpsVars(IUpsSource* usb_ups, const std::vector<NutOverride>* overrides = nullptr);
    // Vero se il valore è un numero JSON valido, scritto così com'è da generateUpsVars;
    // altrimenti (zeri iniziali come "0665", "5.", ".5", "-") va come stringa (#180)
    static bool isJsonNumber(const String& v);
    // Catalogo dei comandi supportati dall'UPS (US-059, US-062):
    // {"connected", "commands": [{name, description, destructive}]}
    // Nessun blocco in Access Point (US-068): la conferma dei distruttivi la chiede la pagina
    static String generateUpsCommands(IUpsSource* usb_ups);
    // Esegue un comando da body {"name": "..."}, distruttivi compresi, in STA come in AP
    // (US-068). Restituisce lo status HTTP e scrive il JSON in response
    static int runUpsCommand(IUpsSource* usb_ups, const String& body, String& response);

    // --- Pagina "UPS Settings" (US-068) ---

    // True per le variabili che la pagina fa confermare prima di applicarle: ups.shutdown,
    // outlet.switchable e outlet.<N>.switchable, input.bypass.*, input.eco.switchable e
    // input.transfer.bypass.forced
    static bool needsConfirmation(const char* name);
    // Catalogo delle variabili scrivibili, nell'ordine di getWritableVariables():
    // {"connected", "variables": [{name, description, value, max_length, enum: [...],
    // driver_side, confirm}]}. Senza host o con UPS scollegato: connected false e lista vuota.
    // US-115: "override": <valore> per le variabili sovrascritte nella pagina NUT Server
    // (assente per le altre), che la pagina mostra bloccate
    static String generateUpsVariables(IUpsSource* usb_ups, const std::vector<NutOverride>* overrides = nullptr);
    // Scrive una variabile da body {"name": "...", "value": "..."} con la logica di SET VAR
    // (NutTable::checkSetValue, poi setVariable() col nome canonico). Il valore ammette
    // solo byte 0x20-0x7E, come il lettore di riga del server NUT. 200 {"success":true,
    // "value": <valore in UPSData dopo la scrittura, null se l'UPS si è scollegato>},
    // altrimenti 400/500/503 con {"error"}.
    // Restituisce lo status HTTP e scrive il JSON in response. Se host_called non è nullptr
    // vi scrive true quando la richiesta è arrivata a setVariable() (l'esito lo registra
    // già l'host), false per i rifiuti precedenti (400 di forma o di validazione, 503)
    // US-115: una variabile con override (overrides) è di sola lettura, come per SET VAR:
    // 400 {"error": OVERRIDDEN_VARIABLE_ERROR} dopo il controllo dell'host
    static int runUpsVariable(IUpsSource* usb_ups, const String& body, String& response,
                              bool* host_called = nullptr, const std::vector<NutOverride>* overrides = nullptr);
    // Riporta al default del driver una variabile lato driver da body {"name": "..."}:
    // 200 {"success":true, "value": <default, null come sopra>}, altrimenti 400/500/503 con
    // {"error"}. host_called
    // come in runUpsVariable, riferito a resetVariable(); overrides come in runUpsVariable
    static int resetUpsVariable(IUpsSource* usb_ups, const String& body, String& response,
                                bool* host_called = nullptr, const std::vector<NutOverride>* overrides = nullptr);
    static constexpr const char* OVERRIDDEN_VARIABLE_ERROR = "Variable overridden in the NUT Server tab";

    // --- Variabili personalizzate della pagina NUT Server (US-115) ---

    static constexpr size_t MAX_OVERRIDES_BODY_LENGTH = 6144;
    // GET /api/nut/overrides e risposta di POST: {"max", "max_value_length",
    // "max_description_length", "overrides": [{key, value, description, ups_value}]}.
    // ups_value è il valore reale dell'UPS per la chiave (per device.mfr/model/serial quello
    // di ups.*), null se l'UPS non la fornisce o non è connesso
    // US-158: anche "ignorelb": {"on", "method": "charge"|"runtime"|"charge+runtime"|"none"|
    // "unknown", "missing": [chiavi delle due coppie assenti]}; "unknown" (e missing vuoto)
    // con l'UPS scollegato
    static String nutOverridesJson(const std::vector<NutOverride>& list, IUpsSource* usb_ups,
                                   bool ignorelb = false);
    // POST /api/nut/ignorelb: {"on": bool}. 0 con on compilato, altrimenti 400
    // {"error":"Invalid request"}
    static int checkIgnoreLbBody(const String& body, bool& on, String& response);
    // POST /api/nut/overrides: {"overrides": [{key, value, description?}]} sostituisce la
    // lista. 0 con next compilato; body oltre MAX_OVERRIDES_BODY_LENGTH, JSON non valido,
    // overrides non array o voce senza key/value stringa (description, se c'è, stringa) →
    // 400 {"error":"Invalid request"}; regola di NutOverrides::checkList violata → 400
    // {"error": NutOverrides::errorMessage, "index": <voce>}
    static int checkNutOverridesBody(const String& body, std::vector<NutOverride>& next, String& response);

    // Nome dell'UPS della configurazione salvata (US-082): la stringa se non vuota,
    // altrimenti NUTServer::defaultUpsName() (chiave assente, null, non stringa o vuota).
    // *defaulted dice se si è usato il default
    static String upsNameFromConfig(JsonVariantConst value, bool* defaulted = nullptr);
    // Controllo di ups_name nel body di POST /api/nut/config (US-082): assente o null resta
    // il valore attuale; non stringa o non valido per NUTServer::isValidUpsName() → 400
    // {"error":"Invalid UPS name"}. Restituisce 0 se il body va bene
    static int checkNutConfigBody(JsonVariantConst body, String& response);
    // 200 reply of POST /api/nut/config (US-124): the settings apply at once, never with a
    // restart. {"success":true,"applied":bool,"restart":false,"changed":bool,
    // "sessions_closed":n}; applied false when no NUT server was there to take them
    static String nutConfigAppliedJson(bool applied, bool changed, unsigned sessions_closed);
    // Body of POST /api/nut/config merged into the saved settings (US-125). next starts as
    // current; ups_name as checkNutConfigBody(). "remove_credentials": true empties username
    // and password (400 "Invalid request" when it is not a bool, or with a non-empty username
    // or password in the same body). Otherwise a string "username" replaces the saved one,
    // even empty, and a non-empty "password" replaces the saved one: empty or absent keeps
    // it. Username and password are both set or both empty, otherwise 400 {"error":"Set both
    // the NUT username and password, or remove the NUT credentials"}. 0 when next is valid
    static int nutConfigFromBody(JsonVariantConst body, const NUTServerConfig& current, NUTServerConfig& next,
                                 String& response);

    // GET /api/board (US-094): {"id","label","led":{present,on,level,levels},
    // "usb":{"ports":[{id,label}],"port"},"auto_shutdown":{on,available,reason}}; "led"
    // absent on a board without LED. US-114: reason "no_ups" / "no_command", absent when
    // available. US-138: "qx":{"protocol","novendor","protocols":[names in probing order],
    // "detected"} only with qx (a Q* driver bound); protocol "" = automatic. US-153:
    // "battery_voltage_reports_one_pack" in "qx". US-180: "led_pin":{"gpio","default",
    // "gpio_max","reserved":[{first,last,reason}] (refused),"caution":[same] and
    // "strapping":[GPIOs] (allowed, with a warning),"conflict": GPIO an enabled W5500 took
    // from the LED, absent without one}, only with led_pin and on a board with the setting.
    // It is not in "led", which is absent when the W5500 took the pin
    static String boardSettingsJson(const BoardConfig& board, const BoardSettings& settings,
                                    AutoShutdownAvailability auto_shutdown, const BoardQxInfo* qx = nullptr,
                                    const BoardLedPinInfo* led_pin = nullptr);
    // POST /api/board: optional led_on (bool), led_level (integer 1-5), usb_port (port id),
    // auto_shutdown (bool, US-114: false always, true only when available), qx_protocol
    // ("" or a protocol name, case-insensitive, saved lower case) and qx_novendor (bool)
    // (US-138), qx_battery_voltage_reports_one_pack (bool, US-153); the Q* ones are accepted
    // also without a Q* UPS, never a restart.
    // 0 with next filled and restart true when the USB port changes; otherwise 400
    // {"error"}: "Invalid request", "Invalid LED level", "Invalid USB port",
    // "No status LED on this board", "UPS not connected", "The UPS offers no shutdown command",
    // "Invalid protocol"
    static int checkBoardSettingsBody(JsonVariantConst body, const BoardConfig& board,
                                      const BoardSettings& current, AutoShutdownAvailability auto_shutdown,
                                      BoardSettings& next, bool& restart, String& response);
    // The optional "led_pin" of POST /api/board (US-180), an integer; applied without a
    // restart. 0 with pin changed only when the key is there; otherwise 400 {"error"} with
    // pin untouched: "Invalid LED pin", the message of checkLedPin() or
    // "GPIO 21 is used by the W5500"
    static int checkLedPinBody(JsonVariantConst body, const BoardLedPinInfo& info, int8_t& pin, String& response);

    // "network" of GET /api/system-status (US-112): type, state ("connected", "connecting",
    // "disconnected", "ap"), ip, gateway, mac ("AA:BB:CC:DD:EE:FF"), dhcp; Wi-Fi also ssid and
    // rssi, Ethernet also link_speed and full_duplex. Fields the link does not have now are
    // left out (no gateway in AP mode, no rssi while connecting, ...)
    static void networkStatusJson(JsonObject net, const NetLinkInfo& info);
    // "ups" of GET /api/system-status: status = ups.model, else device.model, ups.mfr or
    // device.mfr, the first not empty ("Unknown Model" without any of them), and
    // stale (attached UPS with stale data, not while waiting for the first poll), or
    // "Disconnected". US-132: a recognised but unsupported UPS gives status
    // "Not supported yet" and unsupported = IUpsSource::unsupportedDevice()
    static void upsStatusJson(JsonObject ups, IUpsSource* src);
    // "time" of GET /api/system-status, for the clock row of the sidebar: synced (the board has
    // a valid time) and zone (IANA name of the Time settings); with synced also local ("HH:MM" in
    // that zone) and abbr ("CET"). Without a valid time local and abbr are left out
    static void clockStatusJson(JsonObject clock, bool synced, const String& zone, const String& local,
                                const String& abbr);
    // "network.links" of GET /api/config (US-112): the links of the board profile, "wifi"
    // then "ethernet"
    static void networkLinksJson(JsonArray links, const BoardConfig& board);
    // US-126: as above, with "ethernet" after "wifi" also when the user enabled a W5500
    static void networkLinksJson(JsonArray links, const BoardConfig& board, bool spi_eth_enabled);

    // GET /api/network/eth (US-126): {"available":true,"enabled":bool,"pins":{"sck","mosi",
    // "miso","cs","irq","rst"} (null when not set),"strapping":[strapping GPIOs of the board],
    // "led_pins":[status LED GPIOs of the board, data then power; empty without a LED] (US-171),
    // "status":{"state":
    // "off"|"active"|"fallback","reason":"no_chip"|"no_link"|"no_ip"}}; reason absent when "".
    // US-127: "active" can carry no_link / no_ip too, when the board is on Ethernet without
    // a connection (Ethernet mode without a cable, or before the switch to Wi-Fi)
    static String ethSpiJson(const BoardConfig& board, const EthSpiSettings& settings, const char* state,
                             const char* reason);
    // POST /api/network/eth (US-126): {"enabled": bool, "pins": {"sck": n|null, ...}}, a pin
    // missing or null is not set. 0 with next filled, restart = next != current and
    // response = {"success":true,"restart":bool,"warnings":["GPIO 3 is a strapping pin...",
    // then "GPIO 48 is a status LED pin..." (US-171)]};
    // otherwise 400 {"error"}: "Invalid request" (enabled missing or not bool, pins not an
    // object, a pin neither integer nor null) or the message of checkEthSpiSettings()
    static int checkEthSpiBody(JsonVariantConst body, const BoardConfig& board, const EthSpiSettings& current,
                               EthSpiSettings& next, bool& restart, String& response);

    // US-127: as ethSpiJson() above, with "mode":"auto"|"ethernet"|"wifi" after "enabled"
    // (the link to use, PDR 0002 D3) and two more states: "unused" (Wi-Fi mode) and
    // "standby" (the board is on Wi-Fi in AUTO mode, the W5500 waits for the cable)
    static String ethSpiJson(const BoardConfig& board, const EthSpiSettings& settings, NetworkMode mode,
                             const char* state, const char* reason);
    // US-127: as checkEthSpiBody() above, with an optional "mode": "auto", "ethernet" or
    // "wifi". Missing keeps current_mode; another text or type (null too) gives 400
    // INVALID_NETWORK_MODE_ERROR, checked after "enabled" and the pins. restart = the pins
    // or the mode changed. The US-126 overload ignores a "mode" key
    static int checkEthSpiBody(JsonVariantConst body, const BoardConfig& board, const EthSpiSettings& current,
                               NetworkMode current_mode, EthSpiSettings& next, NetworkMode& next_mode,
                               bool& restart, String& response);
    static constexpr const char* INVALID_NETWORK_MODE_ERROR = "Invalid network mode";

    // Error of POST /api/network/hostname for a name outside NetHostname::isValid (US-113)
    static constexpr const char* INVALID_HOSTNAME_ERROR =
        "Invalid hostname: use only letters, digits and hyphens, no hyphen at the start or end, at "
        "most 32 characters";
    // POST /api/network/hostname (US-113): {"hostname": "<name>"}, "" back to the default.
    // 0 with next filled; "hostname" missing or not a string → 400 {"error":"Invalid request"};
    // a name outside NetHostname::isValid → 400 {"error": INVALID_HOSTNAME_ERROR}
    static int checkHostnameBody(JsonVariantConst body, String& next, String& response);
    // "network.hostname" of GET /api/config (US-113): {"name": in use, "custom": saved name
    // ("" for the default), "default": default name of the link}
    static void hostnameJson(JsonObject out, const String& in_use, const String& saved, const String& def);

    // POST /api/network/static-ip (US-162): {"enabled":bool,"ip","mask","gateway","dns1"[,"dns2"]}
    // with dotted IPv4 strings. 0 with next filled. "enabled" missing or not a bool → 400
    // {"error":"Invalid request"}. enabled:false keeps the saved addresses (next = saved, off)
    // and ignores the other fields. enabled:true: a field that is not a valid address, or a
    // rule of StaticIp::validate, → 400 {"error": StaticIp::errorMessage, "field": "ip"|"mask"|
    // "gateway"|"dns1"|"dns2"}; dns2 may be missing or "". next is untouched on an error
    static int checkStaticIpBody(JsonVariantConst body, const StaticIpConfig& saved, StaticIpConfig& next,
                                 String& response);
    // "network.static_ip" of GET /api/config (US-162): {"enabled","ip","mask","gateway","dns1",
    // "dns2","paused"}, "" for an address that is not set. paused: the static IP is saved but
    // this session does not use it (double reset, US-163)
    static void staticIpJson(JsonObject out, const StaticIpConfig& config, bool paused = false);

    // GET /api/logging (US-116): {"syslog":{enabled,host,port,protocol,facility,
    // min_level,rate},"status":{"syslog":{state,target,error,sent,failed,rate_limited,
    // not_ready}},"options":{protocols,facilities,levels,rate_min,rate_max}}
    // GET /api/update (US-155): {"current","release_build","repo","ota_asset_template",
    // "auto_check"}. What the browser needs to compare with the latest GitHub release:
    // ota_asset_template is the release file of this board with "{tag}" in place of the tag,
    // "" when the build has no release files (asset_suffix null)
    static String updateInfoJson(const char* current, const char* repo, const char* asset_suffix,
                                 bool auto_check);
    // "task_stack_free" of the diagnostics of /api/system-status (US-152): {"<task>": bytes},
    // minimum free stack since the task started; a task that does not exist is left out
    static void taskStacksJson(JsonObject out, const TaskStackReading* r, size_t n);
    // Heap figures and failed allocations (US-156), written into the "diagnostics" object of
    // /api/system-status: heap_free, heap_min_free, heap_largest_block, heap_total and
    // "alloc_failed" {count, last?, previous_boot?}. Same keys as the "memory" object of the
    // USB export (UsbDiagJson)
    static void memDiagJson(JsonObject out, const MemDiagData& m);
    // POST /api/update/settings {"auto_check":bool}: 0, or 400 with {"error"}
    static int checkUpdateSettingsBody(JsonVariantConst body, bool& auto_check, String& response);
    // POST /api/system/restart (US-142): nullptr when the board can restart now, otherwise
    // the message of the 409. A firmware upload in progress blocks it
    static const char* restartBlockedReason(bool upload_running);

    // With mqtt (US-168) it adds "mqtt":{enabled,min_level,rate} and "status":{"mqtt":{state,
    // broker_configured,topic,sent,failed,rate_limited,not_ready}}
    static String remoteLogJson(const SyslogSettings& syslog, const SyslogStatus& status,
                                const MqttLogView* mqtt = nullptr);
    // POST /api/logging: {"syslog":{...}} with any of the fields above; the others keep
    // their value. 0 with next filled, otherwise 400 {"error"}: "Invalid request",
    // "Invalid server", "Invalid port", "Invalid protocol", "Invalid facility",
    // "Invalid level", "Invalid rate", "Server required to enable syslog"
    static int checkRemoteLogBody(JsonVariantConst body, const SyslogSettings& current, SyslogSettings& next,
                                  String& response);
    // The "mqtt" object of POST /api/logging (US-168): {enabled,min_level,rate}, any of them;
    // the others keep their value. 0 with next filled, otherwise 400 {"error"}: "Invalid
    // request", "Invalid level", "Invalid rate", "MQTT broker not configured" (turned on
    // without a broker in the MQTT tab)
    static int checkMqttLogBody(JsonVariantConst mqtt, const MqttLogSettings& current, bool broker_configured,
                                MqttLogSettings& next, String& response);

    // GET /api/mqtt (US-168): {"mqtt":{host,port,username,has_password,base_topic,
    // default_base_topic,publish_state,state_interval},"status":{state,idle_reason,broker,
    // client_id,published,failed,error,uses:["log","state"],state_last_s,ups_available,
    // state_status,state_vars},"limits":{host_max,topic_max,user_max,password_max,
    // state_interval_min,state_interval_max}}. state_last_s is null before the first state
    // (US-169). US-170: mqtt.ha_discovery, ha_prefix, default_ha_prefix, status.ha_entities,
    // "discovery" in uses, limits.ha_prefix_max. US-174: status.ha_cleanup_pending, a removal
    // of Home Assistant entities is queued. Never the password
    static String mqttJson(const MqttSettings& settings, const String& default_base, const MqttStatus& status,
                           const MqttStateView& state);
    // POST /api/mqtt {"mqtt":{host,port,username,password,base_topic,remove_password,
    // publish_state,state_interval}}, any of them, merged into current and current_state: an
    // empty or absent password keeps the saved one, "remove_password": true empties it (400
    // "Invalid request" with a non-empty password in the same body). The broker is checked
    // only when the body sends one of its fields, so the UPS state form saves without them.
    // 0 with next valid, otherwise 400 {"error","field"}: "Invalid host", "Invalid port",
    // "Invalid base topic", "Username too long", "Password too long", "Invalid interval"
    // (state_interval), "MQTT broker not configured" (publish_state true without a broker); or
    // {"error":"Invalid request"} for a malformed body
    static int checkMqttBody(JsonVariantConst body, const MqttSettings& current, const MqttStateSettings& current_state,
                             MqttSettings& next, MqttStateSettings& next_state, String& response);
    // The Home Assistant discovery fields of the same body (US-170), checked after
    // checkMqttBody(): {"mqtt":{"ha_discovery":bool,"ha_prefix":string}}, either, merged into
    // current. 0 with next valid, otherwise 400 {"error":"Invalid discovery prefix",
    // "field":"ha_prefix"} or {"error":"Invalid request"}. Accepted with the UPS state off:
    // saved, active only once the UPS state is on
    static int checkMqttDiscoveryBody(JsonVariantConst body, const MqttDiscoverySettings& current,
                                      MqttDiscoverySettings& next, String& response);

    // POST e GET /api/usb/dump/read (US-119): stato della lettura su richiesta dell'export,
    // {"state":"idle|reading|done|interrupted","total","done","read","empty","failed"}
    static String diagReadJson(const DiagReadStatus& status);

    // GET /api/time (US-117): {"time":{ntp,server,zone,dhcp},"status":{state[,local,abbr,
    // utc,since_sync_s][,server,origin,dhcp[,dhcp_server]]},"options":{"zones":[...]}}.
    // server, origin ("configured"|"dhcp"), dhcp ("off"|"none"|"used"|"no_answer") and
    // dhcp_server (only with one) when the state is not "disabled" (US-145)
    static String timeJson(const TimeSettings& time, const TimeStatusView& status);
    // POST /api/time: {"time":{...}} with any of the fields above; the others keep their
    // value. 0 with next filled, otherwise 400 {"error"}: "Invalid request", "Invalid
    // server", "Invalid time zone", "Server required to enable NTP", "Invalid DHCP option"
    static int checkTimeBody(JsonVariantConst body, const TimeSettings& current, TimeSettings& next,
                             String& response);
};

#endif
