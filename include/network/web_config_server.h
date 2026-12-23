#ifndef WEB_CONFIG_SERVER_H
#define WEB_CONFIG_SERVER_H

#include <functional>
#include <WebServer.h>
#include <DNSServer.h>
#include "core/config_manager.h"
#include "IUpsSource.h"
#include "USBHostUPS.h"
#include "AuthPolicy.h"
#include "AuthService.h"
#include "CredentialStore.h"
#include "LoginThrottle.h"
#include "SessionTable.h"
#include "RecoveryWindow.h"
#include "DiagnosticLED.h"
#include "core/board_settings_store.h"
#include "core/led_settings_store.h"
#include "core/auto_shutdown.h"
#include "core/hostname_store.h"
#include "core/static_ip_store.h"
#include "core/eth_spi_store.h"
#include "core/nut_override_store.h"
#include "NUTServer.h"
#include "network/auth_platform.h"
#include "network/network_manager.h"
#include "network/syslog_output.h"
#include "core/update_settings.h"
#include "core/log_settings_store.h"
#include "core/time_settings_store.h"
#include "network/ntp_clock.h"

class LogDispatcher;
class MqttSettingsStore;
class MqttConnection;
class MqttLogOutput;
class MqttStatePublisher;
class MqttDiscoveryPublisher;
struct MqttLogView;
struct ChipTemperatureReading;

class WebConfigServer {
public:
    WebConfigServer(ConfigManager& config_mgr);
    void begin(bool isAPMode);
    void loop();
    void setUPS(USBHostUPS* ups);
    // Active network link: captive portal address, status text, MAC (US-090)
    void setNetwork(AppNetworkManager* network);
    // Double reset on a board without Wi-Fi: new web credentials without the current
    // password for 10 minutes (US-091, PDR 0002 D5)
    void openRecoveryWindow(uint32_t now);
    // Board page (US-094): settings loaded at boot, and the LED to apply changes at once
    void setBoardSettings(BoardSettingsStore* store, const BoardSettings& settings);
    void setStatusLed(DiagnosticLED* led);
    // Customization of the status LED (colours, patterns, battery thresholds, night mode):
    // store and settings loaded at boot. The settings object is the one main.cpp reads, and
    // both run in the same task, so a saved change applies at once
    void setLedSettings(LedSettingsStore* store, LedSettings* settings);
    // Automatic shutdown on low battery (US-114): turned on and off from the Board page
    void setAutoShutdown(AutoShutdown* auto_shutdown);
    // Hostname of the Network page (US-113): store and name loaded at boot ("" = default)
    void setHostnameStore(HostnameStore* store, const String& saved);
    // Static IP of the Network page (US-162): store and configuration loaded at boot.
    // in_use: this session applies it (false after the double reset, US-163)
    void setStaticIpStore(StaticIpStore* store, const StaticIpConfig& saved, bool in_use);
    // W5500 of the Network page (US-126): store, settings and link mode (US-127) loaded at boot
    void setEthSpi(EthSpiStore* store, const EthSpiSettings& settings, NetworkMode mode);
    // Custom variables of the NUT Server page (US-115): the list the NUT server reads,
    // replaced after it is saved, in the same task as the NUT server
    // and ignorelb (US-158), the flag the NUT server and the USB host read
    void setNutOverrides(NvsNutOverrideStore* store, std::vector<NutOverride>* list, bool* ignorelb);
    // NUT server that takes UPS name and credentials at once when they are saved (US-124):
    // same task as the web server, no lock
    void setNutServer(NUTServer* server);
    // Remote logging of the System Logs page (US-116): settings in NVS, applied live to
    // the syslog output. Turning it on starts the log queue and task (US-151)
    void setRemoteLog(LogSettingsStore* store, SyslogOutput* syslog, LogDispatcher* dispatcher);
    // MQTT tab and MQTT output of Remote logging (US-168): broker in NVS "mqtt", applied live
    // to the connection; the output settings go through setRemoteLog's store. The UPS state of
    // the MQTT tab (US-169): settings in the same namespace, applied live to the publisher,
    // which runs in the same task; so does the Home Assistant discovery (US-170)
    void setMqtt(MqttSettingsStore* store, MqttConnection* connection, MqttLogOutput* log_output,
                 MqttStatePublisher* state_publisher, MqttDiscoveryPublisher* discovery_publisher);
    // "Check for updates when the Web UI opens" of Board Settings (US-155): the board only
    // stores it, the browser does the check
    void setUpdateSettings(UpdateSettings* settings);
    // Network time of Board Settings (US-117): settings in NVS, applied live to the clock
    void setTime(TimeSettingsStore* store, NtpClock* clock);
    // Last chip temperature read by loop() (ChipTemperature); the requests only copy it
    void setChipTemperature(const ChipTemperatureReading* reading);

private:
    WebServer server;
    DNSServer dnsServer;
    ConfigManager& config_mgr;
    AppNetworkManager* network = nullptr;
    bool is_ap_mode;

    // Autenticazione della Web UI (ADR 0009); l'ordine di dichiarazione è quello di costruzione
    EspAuthCrypto auth_crypto;
    NvsAuthStorage auth_storage;
    CredentialStore credentials;
    LoginThrottle throttle;
    // failures() del throttle all'ultimo WARN 429: un solo log per finestra di attesa
    uint32_t throttle_logged_failures = 0;
    SessionTable sessions;
    AuthService auth;
    RecoveryWindow recovery;
    BoardSettingsStore* board_store = nullptr;
    BoardSettings board_settings = {};
    DiagnosticLED* status_led = nullptr;
    AutoShutdown* auto_shutdown = nullptr;
    HostnameStore* hostname_store = nullptr;
    String saved_hostname;
    StaticIpStore* static_ip_store = nullptr;
    StaticIpConfig saved_static_ip;
    bool static_ip_in_use = false;
    EthSpiStore* eth_spi_store = nullptr;
    EthSpiSettings eth_spi = { false, -1, -1, -1, -1, -1, -1 };
    NetworkMode eth_mode = NetworkMode::AUTO;
    // Profile with the status LED on the GPIO the user chose (US-180)
    BoardConfig board_with_led = board();
    // Profile of the Board page: board_with_led without the LED when the W5500 of the boot
    // uses one of its pins (US-171). A save of the W5500 does not change it: it restarts the board
    BoardConfig board_in_use = board();
    void updateBoardInUse();
    void handleGetEthSpi();
    void handleSetEthSpi();
    NvsNutOverrideStore* nut_override_store = nullptr;
    std::vector<NutOverride>* nut_overrides = nullptr;
    bool* nut_ignorelb = nullptr; // US-158
    NUTServer* nut_server = nullptr;
    LogSettingsStore* log_store = nullptr;
    SyslogOutput* syslog_output = nullptr;
    LogDispatcher* log_dispatcher = nullptr;
    UpdateSettings* update_settings = nullptr;
    void handleGetUpdate();
    void handleUpdateSettings();
    void handleGetLogging();
    void handleSetLogging();
    MqttSettingsStore* mqtt_store = nullptr;
    MqttConnection* mqtt_connection = nullptr;
    MqttLogOutput* mqtt_log = nullptr;
    MqttStatePublisher* mqtt_state = nullptr;
    MqttDiscoveryPublisher* mqtt_discovery = nullptr;
    // device_id of /api/system-status, from the board MAC (AppNetworkManager::deviceId)
    String deviceId() const;
    // esp32-nut/<device id>: the base topic until the user saves another one
    String mqttDefaultBase() const;
    void handleGetMqtt();
    void handleSetMqtt();
    void handleAbandonMqttCleanup();
    // MQTT part of GET /api/logging; false when the MQTT module is not wired
    bool mqttLogView(MqttLogView& view);
    TimeSettingsStore* time_store = nullptr;
    NtpClock* ntp_clock = nullptr;
    const ChipTemperatureReading* chip_temperature = nullptr;
    void handleGetTime();
    void handleSetTime();

    void handleConnect();
    void handleLogs();
    void handleNutConfig();
    void handleGetNutOverrides();
    void handleSetNutOverrides();
    void handleSetIgnoreLb();
    // Hands ignorelb and the custom values it compares to the USB host (US-158)
    void applyLowBatteryRule();
    void handleGetBoard();
    void handleSetBoard();
    LedSettingsStore* led_store = nullptr;
    LedSettings* led_cfg = nullptr;
    void handleGetLed();
    void handleSetLed();
    void handleLedPreview();
    // US-114: UPS connected and offering shutdown.default
    AutoShutdownAvailability autoShutdownAvailability() const;
    void handleSetHostname();
    void handleSetStaticIp();
    void handleGetConfig();
    void handleUpsVars();
    void handleSystemStatus();
    void handleSystemRestart();
    void handleUpsCommands();
    void handleUpsCommand();
    void handleUpsVariables();
    void handleUpsVariable();
    void handleUpsVariableReset();
    // Chi ha inviato la richiesta, per il log: in AP non c'è sessione, quindi "(AP mode)"
    String webUiUser();
    // WARN per una scrittura o un reset rifiutati prima di arrivare all'host (with_value: scrittura)
    void logVariableRejected(const String& body, bool with_value, const String& response);

    void handleLoginPage();
    void handleAuthLogin();
    void handleAuthStatus();
    void handleAuthCredentials();
    void handleAuthLogout();
    void handleAuthLogoutAll();

    void handleOTAPage();
    void handleOTAUpload();

    // Guard: ogni rotta registrata passa da qui (nessun server.on() diretto)
    WebServer::THandlerFunction guarded(WebServer::THandlerFunction handler);
    // Valore del cookie di sessione della richiesta corrente
    String sessionToken();
    // Set-Cookie che rinnova il Max-Age di "Remember me" ai caricamenti delle pagine (US-148)
    void sendSessionRenewal();
    // Decisione per la richiesta corrente (uri e metodo), senza inviare risposte
    AuthDecision evaluateRequest();
    // false se ha già risposto (302 verso /login o 401 JSON)
    bool authorize();
    // Stessa decisione di authorize() senza risposta (callback di upload OTA)
    bool authorizedQuiet();
    // 415 se il Content-Type non è application/json (anti-CSRF); false se ha risposto
    bool requireJson();
    void sendAuth(const AuthResponse& res);

    bool should_restart = false;
    unsigned long restart_request_time = 0;
    // Upload OTA rifiutato a UPLOAD_FILE_START: chunk e fine sono ignorati (il guard risponde 401)
    bool ota_rejected = false;
    // Un upload multipart autorizzato è partito: senza, il handler finale non dichiara successo
    bool ota_upload_started = false;
    // millis() a UPLOAD_FILE_START: durata dell'upload nel log di successo (US-085)
    uint32_t ota_start_ms = 0;
    // Dati, stato e comandi dell'UPS; usb_ups resta solo per l'export della diagnostica USB
    IUpsSource* ups_source = nullptr;
    USBHostUPS* usb_ups = nullptr;
};

#endif // WEB_CONFIG_SERVER_H
