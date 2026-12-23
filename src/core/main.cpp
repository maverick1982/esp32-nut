#include "core/main.h"
#include "USBHostUPS.h"
#include "network/web_config_server.h"
#include "core/app_logger.h"
#include "core/crash_diag.h"
#include "core/mem_diag.h"
#include "core/task_stack_probe.h"
#include "core/diag_log_policy.h"
#include "core/chip_temperature.h"
#include "core/driver_var_store.h"
#include <Preferences.h>
#include "esp_task_wdt.h"
#include "esp_heap_caps.h"
#include "RestartPolicy.h"
#include "UpsEventLog.h"
#include "UpsStatusLine.h"
#include "ApIdleTimeout.h"
#include "board/board.h"
#include "core/board_settings_store.h"
#include "core/led_settings_store.h"
#include "core/ups_led_flags.h"
#include "core/hostname_store.h"
#include "core/static_ip_store.h"
#include "core/eth_spi_store.h"
#include "core/nut_override_store.h"
#include "core/auto_shutdown.h"
#include "NetBootPlan.h"
#include "core/log_dispatcher.h"
#include "core/update_settings.h"
#include "core/log_settings_store.h"
#include "network/syslog_output.h"
#include "network/ntp_clock.h"
#include "core/mqtt_settings_store.h"
#include "mqtt/mqtt_connection.h"
#include "mqtt/mqtt_log_output.h"
#include "mqtt/mqtt_state_publisher.h"
#include "mqtt/mqtt_discovery_publisher.h"
#include "core/ups_state_view.h"
#include "MqttRunRule.h"
#include "core/time_settings_store.h"

USBHostUPS usb_ups;
ConfigManager config_mgr;
AppNetworkManager network_mgr;
NUTServer nut_server;
DiagnosticLED diagnostic_led;
WebConfigServer web_server(config_mgr);

// Internal temperature sensor, read from loop() (PR #177)
static ChipTemperature chip_temperature;

// Driver-side variables written with SET VAR (ups.delay.*, outlet.*.desc), NVS "nutrw" (US-067)
static NvsDriverVarStore driver_var_store;

// Status LED and UPS USB port chosen in the Board page, NVS "board" (US-094)
static BoardSettingsStore board_settings_store;
static HostnameStore hostname_store;
static StaticIpStore static_ip_store;  // US-162
static EthSpiStore eth_spi_store;  // US-126

// Custom variables of the NUT Server page, NVS "nutovr" (US-115). Read by the NUT server
// and replaced by the web server, both from loop(): no lock needed
static NvsNutOverrideStore nut_override_store;
static std::vector<NutOverride> nut_overrides;
// ignorelb of the NUT Server page (US-158), same namespace, same readers and writer
static bool nut_ignorelb = false;

// Remote logging (US-116, ADR 0012): queue + log task, syslog output, settings in NVS
// "logout"
static LogDispatcher log_dispatcher;
static UpdateSettings update_settings;
static SyslogOutput syslog_output;
static LogSettingsStore log_settings_store;

// MQTT (US-168): broker of the MQTT tab in NVS "mqtt", the shared connection and the MQTT
// output of Remote logging. No client and no MQTT task while every use is off
static MqttSettingsStore mqtt_settings_store;
static MqttConnection mqtt_connection;
static MqttLogOutput mqtt_log_output;
// UPS state on MQTT (US-169): sampled by loop(), sent by the log task
static UpsStateView ups_state_view;
static MqttStatePublisher mqtt_state_publisher;
static MqttDiscoveryPublisher mqtt_discovery_publisher;

// Network time and time zone of Board Settings (US-117, ADR 0009), NVS "time"
static TimeSettingsStore time_settings_store;
static NtpClock ntp_clock;

// shutdown.default once per OB+LB event, option of the Board page (US-114)
static AutoShutdown auto_shutdown;
static const uint32_t AUTO_SHUTDOWN_CHECK_MS = 1000;

// Runs from the loopTask, as INSTCMD and the Web UI commands. It reads the UPS over USB
// only, so it works without network, in AP mode and with an invalid configuration
static void checkAutoShutdown() {
    String status = usb_ups.getUPSStatusString();
    // The command catalog is read only when it can matter
    bool available = AutoShutdown::onBatteryLow(status.c_str()) &&
                     AutoShutdown::offersShutdownDefault(usb_ups.getSupportedCommands());
    if (!auto_shutdown.update(usb_ups.isConnected(), usb_ups.isDataStale(), status.c_str(), available)) return;
    AppLogger::log("WARN", "[CMD] Automatic shutdown: UPS status '%s', sending shutdown.default", status.c_str());
    CommandResult r = usb_ups.executeCommand("shutdown.default");
    if (r == CommandResult::OK) return;  // the host logs "Command shutdown.default: OK via ..."
    if (r == CommandResult::NOT_CONNECTED) {
        // Not sent to the UPS: the event is not used up
        auto_shutdown.restoreArm();
        AppLogger::log("WARN", "[CMD] Automatic shutdown: shutdown.default not run, will retry");
    } else {
        AppLogger::log("WARN", "[CMD] Automatic shutdown: shutdown.default not run, "
                               "no new attempt until the UPS is back on line");
    }
}

// [UPS] status line only when something changes, plus a reminder (US-129), and the WARN
// event lines of a power outage (US-130)
static UpsStatusLine ups_status_line;
static UpsEventLog ups_event_log;
static const uint32_t UPS_STATUS_CHECK_MS = 1000;

static void readFloat(const UPSData& data, const char* key, bool& has, float& value) {
    has = data.hasKey(key);
    if (has) value = data.getFloat(key);
}

static void readUpsSample(UpsStatusSample& s) {
    {
        // The data lock lasts until the end of the block: not held while logging
        auto ups_data = usb_ups.getUPSData();
        const UPSData& data = ups_data.get();
        readFloat(data, "battery.charge", s.hasCharge, s.charge);
        readFloat(data, "battery.runtime", s.hasRuntime, s.runtime);
        readFloat(data, "ups.load", s.hasLoad, s.load);
        readFloat(data, "input.voltage", s.hasInV, s.inV);
        readFloat(data, "output.voltage", s.hasOutV, s.outV);
    }
    const String status = usb_ups.getUPSStatusString();
    strncpy(s.status, status.c_str(), sizeof(s.status) - 1);
    s.status[sizeof(s.status) - 1] = '\0';
}

static void logUpsEvents(const UpsStatusSample& s, uint32_t now) {
    const uint8_t events = ups_event_log.update(s.status, now);
    char line[160];
    if (events & UpsEventLog::ON_BATTERY) {
        UpsEventLog::formatOnBattery(s, line, sizeof(line));
        AppLogger::log("WARN", "%s", line);
    }
    if (events & UpsEventLog::LOW_BATTERY) {
        UpsEventLog::formatLowBattery(s, line, sizeof(line));
        AppLogger::log("WARN", "%s", line);
    }
    if (events & UpsEventLog::POWER_RESTORED) {
        UpsEventLog::formatPowerRestored(s, ups_event_log.outageStartSeen(),
                                         ups_event_log.outageMs(now), line, sizeof(line));
        AppLogger::log("WARN", "%s", line);
    }
}

static void logUpsStatusLine(const UpsStatusSample& s, uint32_t now) {
    if (!ups_status_line.due(s, now)) return;
    char line[160];
    UpsStatusLine::format(s, line, sizeof(line));
    AppLogger::log("INFO", "%s", line);
    ups_status_line.written(s, now);
}

// [DIAG] Stack free and [DIAG] Heap only on a new minimum, plus a reminder (US-165)
static StackLogPolicy stack_log_policy;
static HeapLogPolicy heap_log_policy;
static HourlyThrottle stack_snapshot_warning;

static void logStackAndHeap(uint32_t now) {
    TaskStackReading r[TASK_STACKS_COUNT];
    if (!TaskStackProbe::read(r)) {
        if (stack_snapshot_warning.take(now)) TaskStackProbe::logSnapshotFailed("60 s");
    } else if (stack_log_policy.due(r, now)) {
        // Every watched task in one line (US-152)
        TaskStackProbe::logReadings("60 s", r);
        stack_log_policy.written(r, now);
    }
    const uint32_t min_free = esp_get_minimum_free_heap_size();
    if (heap_log_policy.due(min_free, now)) {
        AppLogger::log("INFO", "[DIAG] Heap: free %u, min free %u, largest block %u bytes",
                       (unsigned)esp_get_free_heap_size(), (unsigned)min_free,
                       (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        heap_log_policy.written(min_free, now);
    }
}

static void checkUpsLog(uint32_t now) {
    // No line without current data; the first reading comes back when they return
    if (!usb_ups.isConnected() || usb_ups.isWaitingFirstData() || usb_ups.isDataStale()) {
        ups_status_line.reset();
        ups_event_log.reset();
        return;
    }
    UpsStatusSample s;
    readUpsSample(s);
    logUpsEvents(s, now);
    logUpsStatusLine(s, now);
}

Preferences boot_prefs;
bool is_ap_mode = false;
bool clear_ap_flag_pending = false;
uint32_t boot_time_ms = 0;

// Double reset window: 3 s after boot the manual_ap flag is cleared. Called by loop() and
// by the W5500 probe of setup() (US-126), so a probe of up to ~20 s does not keep the
// window open: a power cut during the probe must not open the access point at the next boot
static void closeManualApWindow(uint32_t now) {
    if (clear_ap_flag_pending && (now - boot_time_ms > 3000)) {
        boot_prefs.putBool("manual_ap", false);
        clear_ap_flag_pending = false;
        AppLogger::log("INFO", "[MAIN] Manual AP trigger window closed.");
    }
}

// Controlled restarts with growing delays, then degraded mode (review A7)
RestartPolicy restart_policy;

#if NUT_USB_DIAG
void usbDiagBegin();  // src/core/usb_diag.cpp
#endif

// Manual AP mode: back to STA after 10 minutes without stations (US-064)
ApIdleTimeout ap_timeout;

// Task watchdog on the loopTask (issue #47). It replaces a hw_timer whose ISR called
// esp_restart(): unsafe from an ISR, and unable to fire during a panic, when interrupts
// are masked. The TWDT panics instead, so a hang leaves a backtrace and a core dump.
static const uint32_t LOOP_WDT_TIMEOUT_MS = 30000;

static void setupLoopWatchdog() {
    esp_task_wdt_config_t wdt_config = {
        .timeout_ms = LOOP_WDT_TIMEOUT_MS,
        .idle_core_mask = (1 << 0), // keep the IDLE0 check enabled by the Arduino core
        .trigger_panic = true,
    };
    esp_err_t err = esp_task_wdt_reconfigure(&wdt_config);
    if (err == ESP_ERR_INVALID_STATE) {
        err = esp_task_wdt_init(&wdt_config);
    }
    if (err == ESP_OK) {
        err = esp_task_wdt_add(NULL);
    }
    if (err != ESP_OK) {
        AppLogger::log("ERROR", "[MAIN] Task watchdog setup failed: %s", esp_err_to_name(err));
    }
}

// Calcola lo stato diagnostico del sistema a partire dallo stato Wi-Fi e UPS
LedState computeSystemState(bool wifiConnected, bool upsConnected) {
    if (is_ap_mode) {
        return LedState::AP_MODE; // AP mode = AP_MODE
    }
    if (!wifiConnected) {
        return LedState::CONNECTING;
    }
    if (!upsConnected) {
        return LedState::ERROR;
    }
    return LedState::OPERATIONAL;
}

#ifndef UNIT_TEST
// Customization of the status LED (colours, patterns, battery thresholds, night mode).
// Loaded in setup(); the web server edits this same object (same task), so a saved change
// applies at once.
static LedSettingsStore led_settings_store;
static LedSettings led_settings = ledDefaults();

// Hour of the local time from the network clock, -1 while it is not synchronized
static int localHour() {
    int64_t epoch_ms = 0;
    if (!ntp_clock.epochMsAt(millis(), epoch_ms)) return -1;
    struct tm t;
    NtpClock::localTm(epoch_ms, t);
    return t.tm_hour;
}

// Chooses the LED state from the network and the UPS (LedPolicy.h) and draws it. Night mode
// is checked once a second, the state four times a second; neither builds a String.
static void updateStatusLed() {
    const uint32_t now = millis();

    static uint32_t last_night = 0;
    if (now - last_night >= 1000) {
        last_night = now;
        const bool night = ledNightActive(led_settings, localHour());
        diagnostic_led.setNight(night, led_settings.night_level ? ledBrightness(led_settings.night_level) : 0);
    }

    static uint32_t last_state = 0;
    if (now - last_state >= 250) {
        last_state = now;
        LedInputs in;
        in.ap_mode = is_ap_mode;
        in.wifi_connected = network_mgr.isConnected();
        in.ups_connected = usb_ups.isConnected();
        in.data_stale = in.ups_connected && usb_ups.isDataStale();
        in.status = 0;
        in.battery_pct = -1;
        // From the flags of the UPS data, with no String built: this runs four times a second
        if (in.ups_connected && !in.data_stale) in.status = ledFlagsFromUps(usb_ups.getUPSData().get(), &in.battery_pct);
        diagnostic_led.setState(ledComputeState(in, led_settings));
    }
    diagnostic_led.update();
}

void setup() {
    // Prima di tutto: protegge il panic handler se manca la partizione coredump
    CrashDiag::begin();
    // US-156: failed allocations counted from here on, the previous boot handed over
    MemDiag::begin();

    // Log queue before the first line: the boot log reaches the remote outputs once the
    // network is up (US-116). The task starts later, when the outputs are configured.
    // Only with an output on (syslog, MQTT since US-168) or the UPS state on MQTT (US-169:
    // the log task owns the MQTT client): with all of them off (the default) there is no
    // queue and no task, about 14 KB of heap; the Web UI creates them when it turns one on
    // (US-151)
    const SyslogSettings boot_syslog = log_settings_store.loadSyslog();
    const MqttLogSettings boot_mqtt_log = log_settings_store.loadMqttLog();
    const MqttStateSettings boot_mqtt_state = mqtt_settings_store.loadState();
    const bool boot_log_task = boot_syslog.enabled || boot_mqtt_log.enabled || boot_mqtt_state.enabled;
    if (boot_log_task) log_dispatcher.open();

    // Inizializzazione della porta seriale per il debug diagnostico
    Serial.begin(MONITOR_BAUD_RATE);
    delay(1000); // Piccolo delay per stabilizzare la connessione seriale
    AppLogger::log("INFO", "\n--- ESP32 NUT Server Initialized ---");
    CrashDiag::logBootInfo();
    MemDiag::logBootInfo();
    restart_policy = RestartPolicy(CrashDiag::consecutiveRestarts());
    chip_temperature.begin();

    // W5500 wired by the user (US-126): off on every board until enabled in the Network page.
    // Loaded before the LED, which is not started when the W5500 uses one of its pins (US-171)
    EthSpiSettings eth_spi = eth_spi_store.load(board());
    // The LED is on the GPIO of the Board Settings page, the one of the profile by default (US-180)
    BoardSettings board_settings = board_settings_store.load(board());
    const BoardConfig led_profile = boardWithLedPin(board(), board_settings.led_pin);
    const int8_t led_taken = ethSpiLedConflict(led_profile, eth_spi);
    if (led_taken >= 0) {
        AppLogger::log("INFO", "[MAIN] Status LED not started: GPIO %d is used by the W5500", (int)led_taken);
    }
    // Status LED, pins from the profile in use (US-090)
    const BoardConfig led_board = boardWithEthSpi(led_profile, eth_spi);
    diagnostic_led.begin(led_board.led.pin, led_board.led.power_pin);
    diagnostic_led.setBrightness(ledBrightness(board_settings.led_level));
    diagnostic_led.setUserEnabled(board_settings.led_on);
    led_settings = led_settings_store.load();
    diagnostic_led.setStyles(led_settings.styles);
    if (led_settings.boot_test) diagnostic_led.bootTest();  // red, green, blue: checks the LED
    auto_shutdown.setEnabled(board_settings.auto_shutdown);
    if (board_settings.auto_shutdown) {
        AppLogger::log("INFO", "[MAIN] Automatic shutdown on low battery enabled");
    }
    // Hostname of the Network page, "" for the default of the link (US-113)
    String saved_hostname = hostname_store.load();
    // Static IP of the Network page, off (DHCP) until saved (US-162)
    const StaticIpConfig static_ip = static_ip_store.load();
    // Link to use with the W5500 on (US-127): AUTO until the user picks one
    const NetworkMode net_mode = eth_spi_store.loadMode();

    // Task watchdog sul loopTask (30 secondi)
    setupLoopWatchdog();

    // Gestione NVS flag per AP manuale
    boot_prefs.begin("boot_state", false);
    bool manual_ap_triggered = boot_prefs.getBool("manual_ap", false);

    if (manual_ap_triggered) {
        boot_prefs.putBool("manual_ap", false);
        AppLogger::log("INFO", "[MAIN] Manual AP trigger detected!");
    } else {
        boot_prefs.putBool("manual_ap", true);
        clear_ap_flag_pending = true;
        boot_time_ms = millis();
    }

    // Inizializzazione di ConfigManager
    bool config_ok = config_mgr.begin() && config_mgr.isValid();
    // Which link to start, from the board capabilities (US-090, ADR 0010 §3), the W5500
    // enabled by the user (US-126), the link mode of the Network page (US-127) and the
    // static IP of the station (US-162) and of Ethernet (US-163)
    const NetBootInput net_input = { board().has_wifi, board().has_ethernet, eth_spi.enabled, config_ok,
                                     config_ok && config_mgr.getWifiConfig().ssid.length() > 0,
                                     manual_ap_triggered, net_mode, static_ip.enabled };
    NetBootPlan net_plan = planNetwork(net_input);
    // Before the probe: the Ethernet link is created there (US-163)
    network_mgr.setStaticIp(static_ip, net_plan.static_ip);
    if (eth_spi.enabled && board().has_wifi) {
        AppLogger::log("INFO", "[MAIN] W5500 enabled, link mode %s", networkModeName(net_mode));
    }
    if (net_plan.link == BootLink::ETHERNET && net_plan.fallback != BootLink::NONE) {
        // US-126: Ethernet first. The probe resets the watchdog. Where it falls back to
        // Wi-Fi (or the access point when Wi-Fi is not configured) depends on the mode
        // (needsFallback, US-127): a silent module always, a cable without link or address
        // only in AUTO, where the W5500 stays on standby to come back to Ethernet
        network_mgr.setEthernetConfig(toEthConfig(eth_spi));
        const EthProbeOutcome outcome = network_mgr.probeEthernet(saved_hostname, closeManualApWindow);
        if (needsFallback(net_plan, outcome)) {
            network_mgr.leaveEthernet(net_plan.auto_switch && outcome != EthProbeOutcome::NO_CHIP);
            net_plan = fallbackPlan(net_plan);
            if (outcome == EthProbeOutcome::NO_CHIP) net_plan.auto_switch = false;
        } else if (outcome != EthProbeOutcome::CONNECTED) {
            AppLogger::log("WARN",
                           "[MAIN] Ethernet mode: no connection (%s), staying on Ethernet. Double reset for "
                           "the access point",
                           ethProbeReason(outcome));
        }
    }
    network_mgr.setAutoSwitch(net_plan.auto_switch);
    if (net_plan.auto_switch) {
        AppLogger::log("INFO", "[MAIN] Automatic link choice: Ethernet when the cable is connected, otherwise Wi-Fi");
    }
    if (net_plan.default_config) {
        // No Wi-Fi setup page on this link (a board without Wi-Fi, US-092, or an S3 that
        // joined the network with its W5500 before any setup, US-126): default NUT settings
        // (no credentials, UPS name "ups"), the state an S3 reaches after the Wi-Fi setup
        AppLogger::log("WARN", "[MAIN] No valid configuration: using the default NUT settings");
        config_mgr.setNutConfig(NutConfig());
        config_ok = config_mgr.save() && config_mgr.begin() && config_mgr.isValid();
    }
    web_server.setNetwork(&network_mgr);
    web_server.setChipTemperature(&chip_temperature.reading());
    web_server.setBoardSettings(&board_settings_store, board_settings);
    web_server.setHostnameStore(&hostname_store, saved_hostname);
    web_server.setStaticIpStore(&static_ip_store, static_ip, net_plan.static_ip);
    web_server.setEthSpi(&eth_spi_store, eth_spi, net_mode);
    web_server.setStatusLed(&diagnostic_led);
    web_server.setLedSettings(&led_settings_store, &led_settings);
    web_server.setAutoShutdown(&auto_shutdown);
    nut_override_store.load(nut_overrides);
    if (!nut_overrides.empty()) {
        AppLogger::log("INFO", "[NUT] %u custom variables loaded", (unsigned)nut_overrides.size());
    }
    nut_ignorelb = nut_override_store.loadIgnoreLb();
    if (nut_ignorelb) AppLogger::log("INFO", "[NUT] ignorelb is on");
    web_server.setNutOverrides(&nut_override_store, &nut_overrides, &nut_ignorelb);
    // US-124: the NUT Server page applies UPS name and credentials at once
    web_server.setNutServer(&nut_server);

    if (net_plan.link == BootLink::WIFI_ACCESS_POINT) {
        is_ap_mode = true;
        AppLogger::log("WARN", "[MAIN] Starting in AP mode...");
        network_mgr.begin(board(), net_plan, "", "", saved_hostname);
        // Only the double reset with a valid config has a normal mode to go back to;
        // manual_ap is already cleared, so the restart boots in STA (PDR 0001 D7)
        ap_timeout = ApIdleTimeout(net_plan.ap_idle_timeout);
        ap_timeout.begin(millis());
        if (ap_timeout.isEnabled()) {
            AppLogger::log("INFO", "[MAIN] Manual AP: restart in STA mode after %u min without clients",
                           (unsigned)(ApIdleTimeout::DEFAULT_TIMEOUT_MS / 60000));
        }
        web_server.setUPS(&usb_ups);
        web_server.begin(true);
    } else {
        is_ap_mode = false;
        AppLogger::log("INFO", "[MAIN] Configuration loaded successfully.");
        // Stampa parametri per verifica
        WifiConfig wifi = config_mgr.getWifiConfig();
        NutConfig nut = config_mgr.getNutConfig();
        if (net_plan.link == BootLink::WIFI_STATION) AppLogger::log("INFO", "[MAIN] Wi-Fi SSID: %s\n", wifi.ssid.c_str());
        AppLogger::log("INFO", "[MAIN] NUT UPS Name: %s\n", nut.ups_name.c_str());
        
        // Inizializzazione di AppNetworkManager
        network_mgr.begin(board(), net_plan, wifi.ssid, wifi.password, saved_hostname);
        web_server.setUPS(&usb_ups);
        web_server.begin(false);
    }
    // Boards without Wi-Fi have no AP: the double reset opens the recovery window (US-091)
    if (net_plan.recovery_window) web_server.openRecoveryWindow(millis());

    // Remote logging (US-116, ADR 0012), in AP, Wi-Fi and Ethernet: the syslog output
    // waits for a station or Ethernet link and names the board with the hostname of the
    // Network page (US-113)
    // Network time (US-117): SNTP starts in poll() once a station or Ethernet link is up
    ntp_clock.begin(&network_mgr);
    ntp_clock.configure(time_settings_store.load());

    syslog_output.begin(&network_mgr);
    syslog_output.setClock(&ntp_clock);
    syslog_output.configure(boot_syslog);
    log_dispatcher.addOutput(&syslog_output);

    // MQTT (US-168): the log task owns the client, started only with a use on. Base topic
    // not saved: empty, the connection uses esp32-nut/<device id> once the link is up
    mqtt_connection.begin(&network_mgr);
    mqtt_connection.configure(mqtt_settings_store.load(String("")));
    mqtt_log_output.begin(&mqtt_connection, &ntp_clock);
    mqtt_log_output.configure(boot_mqtt_log);
    log_dispatcher.addOutput(&mqtt_log_output);
    // US-169: the UPS as a NUT client sees it, published by loop()
    ups_state_view.begin(&usb_ups, &nut_server);
    mqtt_discovery_publisher.begin(&mqtt_connection, &network_mgr);
    mqtt_state_publisher.begin(&ups_state_view, &mqtt_connection, &mqtt_discovery_publisher);
    mqtt_state_publisher.configure(boot_mqtt_state);
    mqtt_discovery_publisher.configure(mqtt_settings_store.loadDiscovery(), boot_mqtt_state.enabled);

    if (boot_log_task) log_dispatcher.start();
    web_server.setRemoteLog(&log_settings_store, &syslog_output, &log_dispatcher);
    web_server.setMqtt(&mqtt_settings_store, &mqtt_connection, &mqtt_log_output, &mqtt_state_publisher,
                       &mqtt_discovery_publisher);
    update_settings.begin();
    web_server.setUpdateSettings(&update_settings);
    web_server.setTime(&time_settings_store, &ntp_clock);

    // Inizializzazione della libreria USBHostUPS (sempre attiva)
    // "%s": messages can carry values sent by NUT clients (SET VAR, US-067)
    usb_ups.setLogCallback([](const char* level, const char* msg) {
        AppLogger::log(level, "%s", msg);
    });
    // The host loads the saved values once, before the first connection (US-067)
    usb_ups.setDriverVarStore(&driver_var_store);

    // Delay USB host initialization on cold boot to allow the UPS USB interface to stabilize
    // Many UPS devices (like APC) take a few seconds to properly handle USB requests after power on.
    uint32_t wait_until = 3000;
    while (millis() < wait_until) {
        delay(10);
    }

    usb_ups.setPeripheralMap(board().usb.ports[board_settings.usb_port].peripheral_map);
    usb_ups.setQxSettings(board_settings.qx_protocol, board_settings.qx_novendor,
                          board_settings.qx_one_pack); // US-138, US-153
    {
        // US-146: the custom nominal powers give the ups.realpower estimate
        float real_w = 0.0f, apparent_va = 0.0f;
        NutOverrides::powerNominals(nut_overrides, real_w, apparent_va);
        usb_ups.setCustomPowerNominals(real_w, apparent_va);
    }
    // US-153: the battery values of the custom variables for the Q* driver
    usb_ups.setCustomBattery(NutOverrides::batteryOverrides(nut_overrides));
    // US-158: ignorelb and the custom values it compares, before the first connection
    usb_ups.setLowBatteryRule(NutOverrides::lowBatteryRule(nut_overrides, nut_ignorelb));
    usb_ups.setAutomaticRestartCount(CrashDiag::consecutiveRestarts()); // US-121
    if (!usb_ups.begin()) {
        AppLogger::log("ERROR", "[MAIN] ERROR: USBHostUPS initialization failed!");
    } else {
        AppLogger::log("INFO", "[MAIN] USBHostUPS initialized correctly.");
#if NUT_USB_DIAG
        // Optional build: log every device the USB host enumerates (src/core/usb_diag.cpp)
        usbDiagBegin();
#endif
    }

    // Inizializzazione NUTServer (solo se la configurazione è valida)
    if (config_ok) {
        NutConfig nut_config = config_mgr.getNutConfig();
        NUTServerConfig nut_server_config = {nut_config.username, nut_config.password, nut_config.ups_name};
        // SET VAR refused by the server checks (US-067)
        nut_server.setLogCallback([](const char* level, const char* msg) {
            AppLogger::log(level, "%s", msg);
        });
        nut_server.setOverrides(&nut_overrides);
        nut_server.setIgnoreLb(&nut_ignorelb); // US-158
        if (!nut_server.begin(nut_server_config, &usb_ups)) {
            AppLogger::log("ERROR", "[MAIN] ERROR: NUTServer initialization failed!");
        } else {
            AppLogger::log("INFO", "[MAIN] NUTServer started correctly on port 3493.");
        }
    }
}

void loop() {
    uint32_t now = millis();

    esp_task_wdt_reset();
    chip_temperature.update(now);

    // Check timer per azzeramento flag manual_ap
    closeManualApWindow(now);

    web_server.loop();
    network_mgr.loop();
    MemDiag::loop(now);
    ntp_clock.poll(now);

    // Before the early return for an invalid config (the timer is disabled there anyway)
    if (ap_timeout.isEnabled()) {
        // The station count is read once per second: plenty for a 10 minute timeout
        static uint32_t last_stations = 0;
        static uint32_t last_station_check = 0;
        static uint32_t stations = 0;
        if (now - last_station_check >= 1000) {
            last_station_check = now;
            stations = network_mgr.apStationCount();
        }
        if (stations != last_stations) {
            if (stations > 0) {
                AppLogger::log("INFO", "[MAIN] Manual AP: %u client(s) connected", (unsigned)stations);
            } else {
                AppLogger::log("INFO", "[MAIN] Manual AP: no clients, restart in STA mode in %u min",
                               (unsigned)(ApIdleTimeout::DEFAULT_TIMEOUT_MS / 60000));
            }
            last_stations = stations;
        }
        if (ap_timeout.update(stations, now)) {
            // Reason only, kept in RTC memory and logged after the boot: recordControlledRestart
            // would count it as a USB recovery restart and delay the next one
            AppLogger::log("WARN", "[MAIN] Manual AP: no clients for %u min, restarting in STA mode",
                           (unsigned)(ApIdleTimeout::DEFAULT_TIMEOUT_MS / 60000));
            CrashDiag::recordRestartReason("Manual AP timeout: no clients for 10 min");
            delay(200); // lascia uscire il log sulla seriale
            esp_restart();
        }
    }
    // The UPS is served by its own task (USBHostUPS::begin, review A5b)

    // Recupero USB esaurito: riavvio controllato dal loopTask (mai da ISR), con attese
    // crescenti tra un riavvio e l'altro e modalità degradata oltre la soglia (review A7)
    static RestartPolicy::Decision last_decision = RestartPolicy::Decision::NONE;
    bool ups_healthy = usb_ups.isConnected() && !usb_ups.isDataStale();
    RestartPolicy::Decision decision = restart_policy.update(usb_ups.isRestartRequested(), ups_healthy, now,
                                                             usb_ups.isControlPipeProven());
    if (restart_policy.takeCleared()) {
        CrashDiag::clearConsecutiveRestarts();
        AppLogger::log("INFO", "[MAIN] UPS data healthy: consecutive restart counter cleared");
    }
    if (decision != last_decision) {
        if (decision == RestartPolicy::Decision::WAIT) {
            AppLogger::log("WARN", "[MAIN] Restart #%u in a row delayed by %u s: %s",
                           (unsigned)restart_policy.consecutive() + 1,
                           (unsigned)(restart_policy.msUntilRestart(now) / 1000), usb_ups.getRestartReason());
        } else if (decision == RestartPolicy::Decision::DEGRADED) {
            // The counter survives a restart from the Web UI (US-142): only a UPS that comes
            // back clears it, so the cable is the remedy, not a reboot (issue #78)
            AppLogger::log("ERROR", "[MAIN] Degraded mode: %u restarts in a row, no more restarts (%s; "
                                    "the first: %s). Replug the UPS USB cable.",
                           (unsigned)restart_policy.consecutive(), usb_ups.getRestartReason(),
                           CrashDiag::firstRestartReason()[0] ? CrashDiag::firstRestartReason() : "unknown");
        } else if (decision == RestartPolicy::Decision::NONE) {
            AppLogger::log("INFO", "[MAIN] Restart no longer needed");
        }
        CrashDiag::setDegraded(decision == RestartPolicy::Decision::DEGRADED, usb_ups.isNotEnumeratedRestart());
        last_decision = decision;
    }
    if (decision == RestartPolicy::Decision::RESTART) {
        AppLogger::log("ERROR", "[MAIN] Controlled restart: %s", usb_ups.getRestartReason());
        CrashDiag::recordControlledRestart(usb_ups.getRestartReason());
        // A wanted disconnection: offline on the broker, within a limit that never holds the recovery
        mqtt_connection.announceRestart(MQTT_RESTART_WAIT_MS);
        delay(200); // lascia uscire il log sulla seriale
        esp_restart();
    }

    // US-114: before the early return below, so it also runs with an invalid configuration
    static uint32_t last_auto_shutdown_check = 0;
    if (now - last_auto_shutdown_check >= AUTO_SHUTDOWN_CHECK_MS) {
        last_auto_shutdown_check = now;
        checkAutoShutdown();
    }

    // Se la configurazione non è valida, rimaniamo in modalità di attesa sicura
    if (!config_mgr.isValid()) {
        static uint32_t last_safe_print = 0;
        if (now - last_safe_print >= 5000) {
            last_safe_print = now;
            AppLogger::log("WARN", "[MAIN] WARNING: System in safe waiting mode. Configuration missing or invalid!");
        }
        
        updateStatusLed();
        delay(10);
        return;
    }

    // US-127: after a switch between Ethernet and Wi-Fi the sockets of the NUT clients
    // point to the old address: close them, the clients reconnect to the new one
    static uint32_t last_link_changes = 0;
    if (network_mgr.linkChanges() != last_link_changes) {
        last_link_changes = network_mgr.linkChanges();
        nut_server.closeAllSessions(NUTServer::CloseReason::LinkChanged);
    }

    nut_server.loop();
    // US-169: same task as the NUT server, whose variables it publishes
    mqtt_state_publisher.loop(now);

    static uint32_t last_status_check = 0;
    if (now - last_status_check >= UPS_STATUS_CHECK_MS) {
        last_status_check = now;
        checkUpsLog(now);
    }

    // Stack and heap checked every 60 s, logged only on a new minimum or once an hour (US-165)
    static uint32_t last_stack_log = 0;
    if (now - last_stack_log >= 60000) {
        last_stack_log = now;
        logStackAndHeap(now);
    }

    // Aggiornamento stato LED diagnostico
    updateStatusLed();

    delay(10);
}
#endif

