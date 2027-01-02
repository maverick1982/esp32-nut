#include <unity.h>
#include <string.h>
#include <memory>
#include <string>
#include "QxDriver.h"
#include "QxControl.h"
#include "QxUsbTransports.h"
#include "QxUsbCypress.h"
#include "FirstData.h"
#include "IUpsControlPort.h"
#include "FakeQxUsbPrimitives.h"
#include "FakeQxHostPort.h"
#include "QxLoopbackTransport.h"
#include "QxTestingTables.h"

// US-136, the demonstration: the Q* driver of the host on fake primitives and a fake
// transport. Attach, protocol detection, first full walk, values in the host data, commands,
// stale data after failed polls, the "qx" object of the export, the wait bound of a poll step
// and no primitive called with the host lock held (ADR 0008, ADR 0013 sections 2, 3 and 5).

void setUp(void) {}
void tearDown(void) {}

namespace {

struct Rig {
    FakeQxUsbPrimitives usb{MEGATEC_TESTING, QX_MEGATEC.rejected};
    FakeQxHostPort host;
    QxDriver driver;
    UPSData data; // the host data, published by the driver
    uint32_t longestStep = 0;

    Rig() : driver(std::unique_ptr<QxUsbTransport>(new QxLoopbackTransport(usb)), host, 0x0665, 0x5161) {
        usb.lockFlag = &host.locked;
        driver.setup();
    }

    // A ported transport of QxUsbTransports on a krauler-family fake device (US-137): the
    // commands are string descriptor indices, answered from the Megatec testing_t table
    explicit Rig(const char* transport)
        : driver(QxUsbTransports::create(transport, usb), host, 0x0001, 0x0000) {
        usb.stringDevice = true;
        usb.lockFlag = &host.locked;
        driver.setup();
    }

    // A ported transport of QxUsbTransports on the SET_REPORT + interrupt IN fake device
    // (cypress, US-141), answered from the Megatec testing_t table
    Rig(const char* transport, uint16_t vid, uint16_t pid)
        : driver(QxUsbTransports::create(transport, usb), host, vid, pid) {
        usb.lockFlag = &host.locked;
        driver.setup();
    }

    // One poll step at the time of the fake clock, then 10 ms (POLL_TASK_PERIOD_MS)
    void step() {
        const uint32_t start = usb.clock;
        driver.poll(data, start);
        const uint32_t took = usb.clock - start;
        if (took > longestStep) longestStep = took;
        usb.clock += 10;
    }
    // Steps until the first full walk, at most n
    bool runUntilFirstData(int n = 200) {
        for (int i = 0; i < n && !driver.initialPollDone(); i++) step();
        return driver.initialPollDone();
    }
    // Steps for ms of fake time
    void runFor(uint32_t ms) {
        const uint32_t end = usb.clock + ms;
        while ((int32_t)(usb.clock - end) < 0) step();
    }
    std::string get(const char* key) const {
        const String* v = data.find(key);
        return v ? v->c_str() : "(missing)";
    }
    bool waitingFirstData() const {
        bool timedOut = false;
        String status = UPSData::computeUPSStatusString(data);
        return !firstDataReady(driver.initialPollDone(), status != "Unknown", driver.firstDataWaitBounded(),
                               usb.clock, 30000, timedOut);
    }
};

// The host's port as QxControl sees it, running the driver's commands at once (the real host
// runs them in the poll task)
class ForwardPort : public IUpsControlPort {
public:
    explicit ForwardPort(Rig& r) : _r(r) {}
    void lock() const override {}
    void unlock() const override {}
    bool isConnected() const override { return true; }
    const UPSData& upsData() const override { return _r.data; }
    bool setBeeper(bool) override { return false; }
    CommandResult executeCommand(const char* name, const char* param = nullptr) override {
        return QxControl::instance().executeCommand(*this, name, param);
    }
    std::vector<const UPSCommandInfo*> driverCommands() const override { return _r.driver.commands(); }
    CommandResult runDriverCommand(const char* name, const char* param) override {
        return _r.driver.runCommand(_r.data, name, param);
    }
    NutTable::SetStatus runDriverSetVariable(const char* name, const char* value) override {
        return _r.driver.runSetVariable(_r.data, name, value);
    }
private:
    Rig& _r;
};

bool listed(const std::vector<const UPSCommandInfo*>& cmds, const char* name) {
    for (const auto* c : cmds) {
        if (strcmp(c->name, name) == 0) return true;
    }
    return false;
}

} // namespace

void test_core_of_the_driver_without_hid(void) {
    Rig r;
    TEST_ASSERT_NULL(r.driver.hid());
    TEST_ASSERT_TRUE(r.driver.qx() == &r.driver);
    TEST_ASSERT_EQUAL_STRING("nutdrv_qx", r.driver.getDriverName());
    TEST_ASSERT_FALSE(r.driver.firstDataWaitBounded());
    TEST_ASSERT_TRUE(r.driver.needsInterruptIn());
    TEST_ASSERT_EQUAL_STRING("loopback", r.driver.transportName());
}

// During the link back-off the driver skips its steps, as the HID drivers do: no transfer, no
// exchange, no probing attempt counted
void test_link_backoff_skips_the_step(void) {
    Rig r;
    r.host.paused = true;
    r.runFor(5000);
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL(0, (int)d.exchanges.size());
    TEST_ASSERT_EQUAL(0, d.tries);
    TEST_ASSERT_EQUAL(0, d.failed_cycles);
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    r.host.paused = false;
    TEST_ASSERT_TRUE(r.runUntilFirstData());
}

void test_full_cycle_attach_detect_first_walk_values(void) {
    Rig r;
    TEST_ASSERT_TRUE(r.waitingFirstData());
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_FALSE(r.waitingFirstData());
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Using protocol: Megatec 0.10"));
    // Values in the host data
    TEST_ASSERT_EQUAL_STRING("nutdrv_qx", r.get("driver.name").c_str());
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", r.get("driver.version.data").c_str());
    TEST_ASSERT_EQUAL_STRING("0665", r.get("ups.vendorid").c_str());
    TEST_ASSERT_EQUAL_STRING("5161", r.get("ups.productid").c_str());
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("OL", UPSData::computeUPSStatusString(r.data).c_str());
    TEST_ASSERT_FALSE(r.driver.dataStale());
    // Commands of the protocol, once the init is done
    std::vector<const UPSCommandInfo*> cmds = r.driver.commands();
    TEST_ASSERT_TRUE(listed(cmds, "beeper.toggle"));
    TEST_ASSERT_TRUE(listed(cmds, "shutdown.return"));
    // Never a primitive under the host lock
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

void test_first_data_waits_until_protocol_and_first_walk(void) {
    Rig r;
    // Before the claim: waiting, also long after the 30 s of the HID drivers
    r.usb.muted = true;
    r.runFor(60000);
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    TEST_ASSERT_TRUE(r.waitingFirstData());
    r.usb.muted = false;
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_FALSE(r.waitingFirstData());
}

void test_commands_through_qxcontrol(void) {
    Rig r;
    ForwardPort port(r);
    // No protocol yet: nothing is offered
    TEST_ASSERT_TRUE(r.driver.runCommand(r.data, "beeper.toggle", nullptr) == CommandResult::NOT_SUPPORTED);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    size_t before = r.usb.received().size();
    TEST_ASSERT_TRUE(QxControl::instance().executeCommand(port, "beeper.toggle", nullptr) == CommandResult::OK);
    TEST_ASSERT_EQUAL_UINT(before + 1, r.usb.received().size());
    TEST_ASSERT_EQUAL_STRING("Q\r", r.usb.received().back().c_str());
    // ups.delay.shutdown 30 s by default: S.5 (the answer of megatec_testing[])
    TEST_ASSERT_TRUE(QxControl::instance().executeCommand(port, "shutdown.stayoff", nullptr) == CommandResult::OK);
    TEST_ASSERT_EQUAL_STRING("S.5R0000\r", r.usb.received().back().c_str());
    // Not offered by megatec
    TEST_ASSERT_TRUE(QxControl::instance().executeCommand(port, "outlet.1.load.off", nullptr) ==
                     CommandResult::NOT_SUPPORTED);
    // SET VAR of a server-side variable of the protocol
    TEST_ASSERT_TRUE(QxControl::instance().setVariable(port, "ups.delay.shutdown", "60") == NutTable::SetStatus::OK);
    TEST_ASSERT_EQUAL_STRING("60", r.get("ups.delay.shutdown").c_str());
    // The poll goes on after the commands
    r.runFor(5000);
    TEST_ASSERT_FALSE(r.driver.dataStale());
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

void test_stale_after_consecutive_failed_polls_then_reestablished(void) {
    Rig r;
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    r.usb.muted = true;
    // upsdrv_updateinfo(): 4 failures are not stale yet, the 5th is (QX_MAXTRIES + 2 walks)
    int walks = 0;
    while (!r.driver.dataStale() && walks < 20) {
        r.runFor(QxEngine::DEFAULT_POLLINTERVAL_S * 1000UL);
        walks++;
    }
    TEST_ASSERT_TRUE(r.driver.dataStale());
    TEST_ASSERT_TRUE(walks >= QX_MAXTRIES + 2);
    TEST_ASSERT_TRUE(walks <= QX_MAXTRIES + 3);
    TEST_ASSERT_EQUAL(1, r.host.count("Communications with the UPS lost"));
    r.runFor(10000);
    TEST_ASSERT_EQUAL(1, r.host.count("Communications with the UPS lost"));
    r.usb.muted = false;
    r.runFor(3000);
    TEST_ASSERT_FALSE(r.driver.dataStale());
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Communications with the UPS re-established"));
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

void test_poll_step_stays_within_the_bound_with_a_mute_ups(void) {
    Rig r;
    r.usb.muted = true;
    r.runFor(120000); // probing cycles and back-off
    TEST_ASSERT_TRUE(r.longestStep > 0);
    TEST_ASSERT_TRUE(r.longestStep <= qxStepBoundMs(QxLoopbackTransport::BUDGET_MS));
    // Mute while polling too
    Rig p;
    TEST_ASSERT_TRUE(p.runUntilFirstData());
    p.usb.muted = true;
    p.runFor(60000);
    TEST_ASSERT_TRUE(p.longestStep <= qxStepBoundMs(QxLoopbackTransport::BUDGET_MS));
    TEST_ASSERT_TRUE(qxStepBoundMs(QxLoopbackTransport::BUDGET_MS) <= QX_STEP_BOUND_MAX_MS);
}

void test_not_supported_when_no_protocol_claims(void) {
    Rig r;
    r.usb.muted = true;
    // Until the end of the first probing cycle: the back-off starts
    for (int i = 0; i < 10000 && r.host.count("Device not supported!") == 0; i++) r.step();
    TEST_ASSERT_EQUAL(1, r.host.count("Device not supported!"));
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_EQUAL_STRING("not_supported", d.probe.c_str());
    TEST_ASSERT_EQUAL_STRING("", d.protocol.c_str());
    TEST_ASSERT_TRUE(d.failed_cycles >= 1);
    TEST_ASSERT_TRUE(d.retry_ms >= QxProber::FIRST_RETRY_MS);
    // The cycle that ended (ADR 0014): every protocol of the list, QX_MAXTRIES tries each
    TEST_ASSERT_TRUE(d.probe_ms > 0);
    TEST_ASSERT_TRUE(d.probe_attempts.size() >= 7);
    TEST_ASSERT_EQUAL_STRING("Voltronic 0.15", d.probe_attempts[0].protocol.c_str());
    for (const UsbDiagQxAttempt& a : d.probe_attempts) TEST_ASSERT_EQUAL_MESSAGE(QX_MAXTRIES, a.tries, a.protocol.c_str());
}

// The detection time runs past the start of the claiming step: the prober reads the clock of
// the transport for the length of the claim (#161: "found in 0.0 s" after a 0.4 s claim)
void test_detection_time_includes_the_claiming_commands(void) {
    Rig r;
    const uint32_t first = r.usb.clock;
    uint32_t claimStep = first;
    for (int i = 0; i < 1000 && r.host.count("Using protocol") == 0; i++) {
        claimStep = r.usb.clock;
        r.step();
    }
    TEST_ASSERT_EQUAL(1, r.host.count("Using protocol"));
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_TRUE(d.probe_ms > claimStep - first);
}

void test_diagnostics_keep_the_last_20_exchanges(void) {
    Rig r;
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    r.runFor(60000); // many more walks
    r.usb.muted = true;
    r.runFor(QxEngine::DEFAULT_POLLINTERVAL_S * 1000UL + 10);
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_TRUE(d.present);
    TEST_ASSERT_EQUAL_STRING("loopback", d.transport.c_str());
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", d.protocol.c_str());
    TEST_ASSERT_EQUAL_STRING("claimed", d.probe.c_str());
    TEST_ASSERT_EQUAL_UINT(QxExchangeLog::CAPACITY, d.exchanges.size());
    // Oldest first: an answered Q1, then the failed one at the end
    const UsbDiagQxExchange& ok = d.exchanges[0];
    TEST_ASSERT_EQUAL_STRING("Q1\r", ok.command.c_str());
    TEST_ASSERT_EQUAL_INT32((int32_t)ok.answer.size(), ok.length);
    TEST_ASSERT_EQUAL('(', ok.answer[0]);
    TEST_ASSERT_EQUAL('\r', ok.answer.back());
    TEST_ASSERT_EQUAL_STRING("", ok.error.c_str());
    const UsbDiagQxExchange& bad = d.exchanges.back();
    TEST_ASSERT_EQUAL_INT32(QX_USB_ERR_TIMEOUT, bad.length);
    TEST_ASSERT_TRUE(bad.answer.empty());
    TEST_ASSERT_EQUAL_STRING("ESP_ERR_TIMEOUT", bad.error.c_str());
    TEST_ASSERT_TRUE(bad.uptime_ms > ok.uptime_ms);
    TEST_ASSERT_TRUE(bad.duration_ms >= QX_CTRL_TIMEOUT_MS);
}

void test_exchange_log_ring_drops_the_oldest(void) {
    QxExchangeLog log;
    char cmd[8];
    for (int i = 0; i < 21; i++) {
        snprintf(cmd, sizeof(cmd), "C%d\r", i);
        log.add(cmd, strlen(cmd), nullptr, 0, (uint32_t)i, 1, "");
    }
    TEST_ASSERT_EQUAL_UINT(20, log.size());
    TEST_ASSERT_EQUAL_STRING("C1\r", log.at(0).command);
    TEST_ASSERT_EQUAL_STRING("C20\r", log.at(19).command);
    // A long answer is truncated and flagged
    uint8_t big[200];
    memset(big, 'x', sizeof(big));
    log.add("Q1\r", 3, big, 200, 99, 1, "");
    TEST_ASSERT_TRUE(log.at(19).truncated);
    TEST_ASSERT_EQUAL_UINT(QxExchange::ANSWER_MAX, log.at(19).answerLen);
    TEST_ASSERT_EQUAL_INT32(200, log.at(19).result);
}

// US-146: a Q* UPS that reports ups.load gets the ups.realpower estimate from the custom
// nominal power; publish() keeps it (the shadow never has it) and drops it with the load
void test_custom_nominal_gives_realpower_on_qx(void) {
    Rig r;
    r.data.setCustomPowerNominals(1000, 0);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    const String* load = r.data.find("ups.load");
    TEST_ASSERT_NOT_NULL(load);
    String expected((long)lround(load->toFloat() * 1000.0 / 100.0));
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), r.get("ups.realpower").c_str());
    TEST_ASSERT_TRUE(r.data.realPowerEstimated());
    // Later walks publish again: the estimate stays
    r.runFor(5000);
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), r.get("ups.realpower").c_str());
    // New settings drop the values of the protocol: no load, no estimate
    r.driver.configure("", QxOptions());
    r.step();
    TEST_ASSERT_FALSE(r.data.hasKey("ups.load"));
    TEST_ASSERT_FALSE(r.data.hasKey("ups.realpower"));
    TEST_ASSERT_FALSE(r.data.realPowerEstimated());
}

// US-146: without a nominal power a Q* UPS has no ups.realpower, as before
void test_no_nominal_no_realpower_on_qx(void) {
    Rig r;
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_TRUE(r.data.hasKey("ups.load"));
    TEST_ASSERT_FALSE(r.data.hasKey("ups.realpower"));
}

void test_setup_after_a_recovery_probes_again_and_keeps_the_values(void) {
    Rig r;
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    r.driver.setup();
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    TEST_ASSERT_TRUE(r.driver.commands().empty());
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("probing", d.probe.c_str());
    r.step();
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_EQUAL(2, r.host.count("[Q*] Using protocol: Megatec 0.10"));
}

void test_transports_of_the_registry_rows(void) {
    FakeQxUsbPrimitives usb(nullptr);
    // The transports of the DriverRegistry Q* rows (qx_usb_id[] of nutdrv_qx): the krauler
    // family (US-137) and cypress (US-141) are ported, the others stay "not supported yet"
    struct Ported { const char* name; uint32_t budget; bool interruptIn; };
    const Ported ported[] = { { "krauler", 3000, false }, { "fabula", 3000, false }, { "hunnox", 4500, false },
                              { "cypress", 5250, true } };
    for (const Ported& p : ported) {
        std::unique_ptr<QxUsbTransport> t = QxUsbTransports::create(p.name, usb);
        TEST_ASSERT_NOT_NULL_MESSAGE(t.get(), p.name);
        TEST_ASSERT_EQUAL_STRING(p.name, t->name());
        TEST_ASSERT_EQUAL_UINT32(p.budget, t->commandBudgetMs());
        TEST_ASSERT_EQUAL_MESSAGE(p.interruptIn, t->needsInterruptIn(), p.name);
    }
    TEST_ASSERT_EQUAL(4, (int)QxUsbTransports::count());
    const char* names[] = { "ablerex", "phoenixtec", "ippon", "phoenix",
                            "sgs", "omron", "fuji", "snr", "armac" };
    for (const char* n : names) {
        TEST_ASSERT_NULL_MESSAGE(QxUsbTransports::create(n, usb).get(), n);
    }
    TEST_ASSERT_NULL(QxUsbTransports::create(nullptr, usb).get());
    // Every transport registered keeps the poll step bound (US-137 adds rows)
    for (size_t i = 0; i < QxUsbTransports::count(); i++) {
        TEST_ASSERT_TRUE_MESSAGE(qxStepBoundMs(QxUsbTransports::budgetAt(i)) <= QX_STEP_BOUND_MAX_MS,
                                 QxUsbTransports::nameAt(i));
    }
}

void test_deadline_of_the_command_is_set_and_cleared(void) {
    FakeQxUsbPrimitives usb(MEGATEC_TESTING);
    QxLoopbackTransport t(usb);
    usb.muted = true;
    char buf[64] = {0};
    const uint32_t start = usb.clock;
    TEST_ASSERT_EQUAL_INT(QX_USB_ERR_TIMEOUT, t.command("Q1\r", 3, buf, sizeof(buf)));
    TEST_ASSERT_TRUE(usb.clock - start <= QxLoopbackTransport::BUDGET_MS + QX_CTRL_TIMEOUT_MS);
    // Deadline cleared: a later transfer is not refused as past the budget
    usb.muted = false;
    usb.clock += 100000;
    TEST_ASSERT_TRUE(t.command("Q1\r", 3, buf, sizeof(buf)) > 0);
    TEST_ASSERT_EQUAL('(', buf[0]);
}

// US-137 (review of US-136, point 2): after a recovery another protocol is claimed; the keys
// only the previous one published leave the host data, the identity keys stay
void test_protocol_change_drops_the_previous_values(void) {
    Rig r;
    // The I reply of the testing table has no number as battery.runtime (US-188)
    r.usb.device.override("I\r", "#MegaTecabcedfhi k130v12345 v3.400000\r");
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", r.get("driver.version.data").c_str());
    // From the I command of Megatec, not of the Q1-only UPS
    TEST_ASSERT_TRUE(r.data.find("ups.serial") != nullptr);
    TEST_ASSERT_TRUE(r.data.find("battery.runtime") != nullptr);

    // The UPS behind the bridge answers only Q1 now: in NUT INNOVATAE claims it (US-134)
    r.usb.device.setTable(Q1_TESTING, QX_Q1.rejected);
    r.usb.device.override("I\r", nullptr);
    r.driver.setup(); // recovery of the host
    UsbDiagQx d;
    for (int i = 0; i < 2000; i++) {
        r.step();
        r.driver.fillDiagnostics(d);
        if (d.probe == "claimed") break;
    }
    TEST_ASSERT_EQUAL_STRING("INNOVATAE 0.01", d.protocol.c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Protocol changed from Megatec 0.10 to INNOVATAE 0.01"));
    TEST_ASSERT_NULL(r.data.find("ups.serial"));
    TEST_ASSERT_NULL(r.data.find("battery.runtime"));
    TEST_ASSERT_EQUAL_STRING("nutdrv_qx", r.get("driver.name").c_str());
    TEST_ASSERT_EQUAL_STRING("0665", r.get("ups.vendorid").c_str());
    TEST_ASSERT_EQUAL_STRING("5161", r.get("ups.productid").c_str());

    // The first walk of the new protocol fills its keys again
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_EQUAL_STRING("INNOVATAE 0.01", r.get("driver.version.data").c_str());
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_NULL(r.data.find("ups.serial"));
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// --- US-193: after an init that fails the values are read again (issue #235) ---

namespace {

// Mains at 207 V and the boost bit on. With the output still off, as while the UPS starts after
// a shutdown.return, the ratio of the voltages makes no sense and the init fails, as in NUT
const char* const BOOST_OUTPUT_OFF = "(207.0 000.0 000.0 000 00.0 27.6 --.- 00101001\r";
const char* const BOOST = "(207.0 000.0 227.5 002 50.0 27.6 --.- 00101001\r";
const char* const INIT_FAILED = "[Q*] Can't initialise data, new probe in 30 s";

struct MustekRig : Rig {
    explicit MustekRig(const char* status) {
        usb.device.setTable(MUSTEK_TESTING, QX_MUSTEK.rejected);
        answer(status);
    }
    void answer(const char* status) { usb.device.override("QS\r", status); }
    bool runUntilInitFailed(int times) {
        for (int i = 0; i < 4000 && host.count(INIT_FAILED) < times; i++) step();
        return host.count(INIT_FAILED) == times;
    }
    std::string status() const { return UPSData::computeUPSStatusString(data).c_str(); }
};

} // namespace

void test_init_recovers_after_an_answer_with_the_output_off(void) {
    MustekRig r(BOOST_OUTPUT_OFF);
    TEST_ASSERT_TRUE(r.runUntilInitFailed(1));
    r.answer(BOOST);
    TEST_ASSERT_TRUE(r.runUntilFirstData(4000));
    TEST_ASSERT_EQUAL(1, r.host.count(INIT_FAILED));
    TEST_ASSERT_EQUAL_STRING("Mustek 0.08", r.get("driver.version.data").c_str());
    TEST_ASSERT_EQUAL_STRING("OL BOOST", r.status().c_str());
    TEST_ASSERT_EQUAL_STRING("227.5", r.get("output.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("2", r.get("ups.load").c_str());
    TEST_ASSERT_EQUAL_STRING("50.0", r.get("input.frequency").c_str());
    TEST_ASSERT_FALSE(r.driver.dataStale());
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// recoverInterface() of the host starts the same driver again, with the values it had
void test_restarted_driver_recovers_by_the_second_init(void) {
    MustekRig r("(226.0 000.0 000.0 000 00.0 27.6 --.- 00001001\r");
    TEST_ASSERT_TRUE(r.runUntilFirstData(4000));
    TEST_ASSERT_EQUAL_STRING("0.0", r.get("output.voltage").c_str());
    TEST_ASSERT_FALSE(r.driver.dataStale());
    r.driver.setup();
    r.answer(BOOST);
    TEST_ASSERT_TRUE(r.runUntilFirstData(8000));
    TEST_ASSERT_TRUE(r.host.count(INIT_FAILED) <= 1);
    TEST_ASSERT_EQUAL_STRING("OL BOOST", r.status().c_str());
    TEST_ASSERT_EQUAL_STRING("227.5", r.get("output.voltage").c_str());
}

// The old values must not pass for good ones. The delays of the user do not come from the UPS
void test_failed_init_leaves_no_old_values(void) {
    MustekRig r("(226.0 000.0 226.0 002 50.0 27.6 --.- 00001001\r");
    TEST_ASSERT_TRUE(r.runUntilFirstData(4000));
    TEST_ASSERT_TRUE(r.driver.runSetVariable(r.data, "ups.delay.shutdown", "120") == NutTable::SetStatus::OK);
    r.runFor(3000);
    TEST_ASSERT_EQUAL_STRING("120", r.get("ups.delay.shutdown").c_str());

    r.answer("(226.0 000.0 226.0 002 50.0 27.6 --.- 0x001001\r"); // not a status bit
    r.driver.setup();
    TEST_ASSERT_TRUE(r.runUntilInitFailed(1));
    TEST_ASSERT_TRUE(r.driver.dataStale());
    for (const auto& p : r.data.getAll()) {
        const std::string key = p.key.c_str();
        const bool kept = key == "driver.name" || key == "ups.vendorid" || key == "ups.productid" ||
                          key == "ups.delay.shutdown" || key == "ups.delay.start";
        TEST_ASSERT_TRUE_MESSAGE(kept, key.c_str());
    }
    TEST_ASSERT_EQUAL_STRING("nutdrv_qx", r.get("driver.name").c_str());
    TEST_ASSERT_EQUAL_STRING("0665", r.get("ups.vendorid").c_str());
    TEST_ASSERT_EQUAL_STRING("5161", r.get("ups.productid").c_str());

    r.answer(BOOST);
    while (!r.driver.initialPollDone()) {
        TEST_ASSERT_TRUE(r.driver.dataStale());
        r.step();
        TEST_ASSERT_TRUE(r.usb.clock < 600000);
    }
    TEST_ASSERT_FALSE(r.driver.dataStale());
    TEST_ASSERT_EQUAL_STRING("OL BOOST", r.status().c_str());
    TEST_ASSERT_EQUAL_STRING("120", r.get("ups.delay.shutdown").c_str());
}

void test_init_that_keeps_failing_is_tried_every_30_s(void) {
    MustekRig r(BOOST_OUTPUT_OFF);
    TEST_ASSERT_TRUE(r.runUntilInitFailed(1));
    for (int n = 2; n <= 5; n++) {
        const uint32_t since = r.usb.clock;
        TEST_ASSERT_TRUE(r.runUntilInitFailed(n));
        TEST_ASSERT_TRUE(r.usb.clock - since >= QxDriver::INIT_RETRY_MS);
        TEST_ASSERT_TRUE(r.usb.clock - since < 2 * QxDriver::INIT_RETRY_MS);
    }
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
}

// --- US-138: protocol and novendor from Board Settings ---

// Before the first poll configure() only stores the settings: nothing dropped, nothing logged
void test_configure_before_start_keeps_data(void) {
    Rig r;
    QxOptions opt;
    opt.novendor = true;
    r.driver.configure("megatec", opt);
    TEST_ASSERT_EQUAL(0, r.host.count("Settings changed"));
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("megatec", d.forced_protocol.c_str());
    TEST_ASSERT_TRUE(d.novendor);
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", r.driver.claimedProtocol());
}

// A change while polling: the detection starts again with the new protocol, the values of the
// previous one leave the host data, the identity keys stay
void test_configure_restarts_detection(void) {
    Rig r;
    TEST_ASSERT_EQUAL_STRING("", r.driver.claimedProtocol());
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_TRUE(r.data.find("ups.serial") != nullptr);
    TEST_ASSERT_FALSE(r.driver.commands().empty());

    const size_t sentBefore = r.usb.received().size();
    r.driver.configure("zinto", QxOptions()); // the megatec fake does not answer FW?
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Settings changed (protocol: zinto, novendor: off, battery_voltage_reports_one_pack: off): detecting the protocol again"));
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    TEST_ASSERT_TRUE(r.driver.commands().empty());
    TEST_ASSERT_EQUAL_STRING("", r.driver.claimedProtocol());
    r.step();
    TEST_ASSERT_NULL(r.data.find("ups.serial"));
    TEST_ASSERT_NULL(r.data.find("input.voltage"));
    TEST_ASSERT_NULL(r.data.find("driver.version.data"));
    TEST_ASSERT_EQUAL_STRING("nutdrv_qx", r.get("driver.name").c_str());
    TEST_ASSERT_EQUAL_STRING("0665", r.get("ups.vendorid").c_str());
    TEST_ASSERT_EQUAL_STRING("5161", r.get("ups.productid").c_str());
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("zinto", d.forced_protocol.c_str());
    TEST_ASSERT_FALSE(d.novendor);
    // Only zinto is tried: no claim, so no first data
    r.runFor(5000);
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    TEST_ASSERT_TRUE(r.usb.received().size() > sentBefore);
    for (size_t i = sentBefore; i < r.usb.received().size(); i++) {
        const std::string& c = r.usb.received()[i];
        TEST_ASSERT_TRUE_MESSAGE(c == "Q1\r" || c == "FW?\r", c.c_str());
    }
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// Back to automatic: the line says "auto" and megatec is found again
void test_configure_back_to_automatic(void) {
    Rig r;
    r.driver.configure("zinto", QxOptions());
    r.runFor(1000);
    r.driver.configure("", QxOptions());
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Settings changed (protocol: auto, novendor: off, battery_voltage_reports_one_pack: off)"));
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", r.get("driver.version.data").c_str());
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("", d.forced_protocol.c_str());
}

// The demonstration of #91 on the fake: a hunnox device behind the hunnox transport is claimed
// by protocol = hunnox with novendor (Q1 only, no 0x0c in the preamble), and reaches the
// first walk with battery.charge from BL
void test_hunnox_with_novendor_reaches_the_first_walk(void) {
    Rig r("hunnox");
    r.usb.device.setTable(HUNNOX_TESTING, QX_HUNNOX.rejected);
    QxOptions opt;
    opt.novendor = true;
    r.driver.configure("hunnox", opt);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("Hunnox 0.03", r.get("driver.version.data").c_str());
    TEST_ASSERT_EQUAL_STRING("100", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("Q1\r", r.usb.received().front().c_str());
    for (const auto& c : r.usb.stringCalls) TEST_ASSERT_NOT_EQUAL(0x0c, c.index);
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("Hunnox 0.03", d.protocol.c_str());
    TEST_ASSERT_EQUAL_STRING("hunnox", d.forced_protocol.c_str());
    TEST_ASSERT_TRUE(d.novendor);
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// Without novendor the same device is not claimed: FW? is echoed by the transport (#91)
void test_hunnox_without_novendor_is_not_claimed(void) {
    Rig r("hunnox");
    r.usb.device.setTable(HUNNOX_TESTING, QX_HUNNOX.rejected);
    r.driver.configure("hunnox", QxOptions());
    r.runFor(20000);
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    UsbDiagQx d;
    r.driver.fillDiagnostics(d);
    TEST_ASSERT_EQUAL_STRING("", d.protocol.c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("Protocol hunnox did not claim the UPS"));
}

// #91, qx-hunnox-v2: Q1 failed on the VIDA because usb_get_string_simple() refuses its
// strings (NUT needs langid_fix = 0x0409). The transport switches to langid_fix by itself,
// says it once in the System Log and in the export, and the protocol is claimed.
void test_hunnox_with_a_broken_langid_list_switches_to_langid_fix(void) {
    Rig r("hunnox");
    r.usb.device.setTable(HUNNOX_TESTING, QX_HUNNOX.rejected);
    r.usb.brokenLangidList = true;
    QxOptions opt;
    opt.novendor = true;
    r.driver.configure("hunnox", opt);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("Hunnox 0.03", r.get("driver.version.data").c_str());
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    r.runFor(60000);
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] The UPS answers only with LANGID 0x0409: langid_fix = 0x0409 applied"));
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_EQUAL_STRING("0x0409", d.langid_fix.c_str());
    TEST_ASSERT_TRUE(d.string_failure);
    TEST_ASSERT_EQUAL(3, d.sf_index);
    TEST_ASSERT_EQUAL_INT32(QX_USB_ERR_IO, d.sf_result);
    TEST_ASSERT_EQUAL_INT32(2, d.sf_langids_length);
    TEST_ASSERT_EQUAL(2, (int)d.sf_langids.size());
    TEST_ASSERT_FALSE(d.sf_answer_asked);
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// A device that answers usb_get_string_simple() keeps it: no langid_fix, no failure
void test_hunnox_with_a_good_langid_list_keeps_the_simple_read(void) {
    Rig r("hunnox");
    r.usb.device.setTable(HUNNOX_TESTING, QX_HUNNOX.rejected);
    QxOptions opt;
    opt.novendor = true;
    r.driver.configure("hunnox", opt);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL(0, r.host.count("langid_fix"));
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_EQUAL_STRING("", d.langid_fix.c_str());
    TEST_ASSERT_FALSE(d.string_failure);
}

// --- US-137: the krauler family on the driver ---

namespace {
const char* const KRAULER_FAMILY[] = { "krauler", "fabula", "hunnox" };
}

// The demonstration: a UPS behind krauler, fabula or hunnox reaches the protocol claim and the
// first full walk, as with NUT (mustek and megatec/old probe with QS and D, which these
// transports cannot encode: echoed, so not claimed; then Megatec with Q1 and I)
void test_krauler_family_reaches_the_protocol_and_first_walk(void) {
    for (const char* name : KRAULER_FAMILY) {
        Rig r(name);
        TEST_ASSERT_TRUE_MESSAGE(r.runUntilFirstData(), name);
        UsbDiagQx d;
        r.host.lock();
        r.driver.fillDiagnostics(d);
        r.host.unlock();
        TEST_ASSERT_EQUAL_STRING_MESSAGE(name, d.transport.c_str(), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Megatec 0.10", d.protocol.c_str(), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("claimed", d.probe.c_str(), name);
        TEST_ASSERT_EQUAL_MESSAGE(1, r.host.count("[Q*] Using protocol: Megatec 0.10"), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("215.0", r.get("input.voltage").c_str(), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("OL", UPSData::computeUPSStatusString(r.data).c_str(), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0001", r.get("ups.vendorid").c_str(), name);
        TEST_ASSERT_FALSE_MESSAGE(r.driver.needsInterruptIn(), name);
        TEST_ASSERT_EQUAL_MESSAGE(0, r.usb.callsUnderLock, name);
        TEST_ASSERT_TRUE_MESSAGE(r.longestStep <= qxStepBoundMs(r.driver.transportBudgetMs()), name);
    }
}

void test_krauler_exchanges_in_the_export(void) {
    Rig r("krauler");
    // The probing: the first exchanges include the echo of a command krauler cannot encode
    bool echoSeen = false;
    for (int i = 0; i < 200 && !echoSeen && !r.driver.initialPollDone(); i++) {
        r.step();
        UsbDiagQx d;
        r.host.lock();
        r.driver.fillDiagnostics(d);
        r.host.unlock();
        for (const UsbDiagQxExchange& x : d.exchanges) {
            if (x.command != "QS\r") continue;
            // Echoed at once: the command itself, no transfer, no time
            TEST_ASSERT_EQUAL_INT32(3, x.length);
            TEST_ASSERT_EQUAL_STRING("QS\r", std::string(x.answer.begin(), x.answer.end()).c_str());
            TEST_ASSERT_EQUAL_UINT32(0, x.duration_ms);
            TEST_ASSERT_EQUAL_STRING("", x.error.c_str());
            echoSeen = true;
        }
    }
    TEST_ASSERT_TRUE(echoSeen);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    bool q1Seen = false;
    for (const UsbDiagQxExchange& x : d.exchanges) {
        if (x.command != "Q1\r") continue;
        TEST_ASSERT_TRUE(x.length > 0);
        TEST_ASSERT_EQUAL('(', x.answer[0]);
        TEST_ASSERT_EQUAL('\r', x.answer.back());
        q1Seen = true;
    }
    TEST_ASSERT_TRUE(q1Seen);
    // A failed read: the primitive error is in the export
    r.usb.muted = true;
    r.runFor(QxEngine::DEFAULT_POLLINTERVAL_S * 1000UL + 10);
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    const UsbDiagQxExchange& bad = d.exchanges.back();
    TEST_ASSERT_EQUAL_INT32(QX_USB_ERR_TIMEOUT, bad.length);
    TEST_ASSERT_EQUAL_STRING("ESP_ERR_TIMEOUT", bad.error.c_str());
}

void test_krauler_family_step_bound_with_a_mute_ups(void) {
    for (const char* name : KRAULER_FAMILY) {
        Rig r(name);
        r.usb.muted = true;
        r.runFor(60000);
        TEST_ASSERT_TRUE_MESSAGE(r.longestStep > 0, name);
        TEST_ASSERT_TRUE_MESSAGE(r.longestStep <= qxStepBoundMs(r.driver.transportBudgetMs()), name);
        // Mute while polling too
        Rig p(name);
        TEST_ASSERT_TRUE_MESSAGE(p.runUntilFirstData(), name);
        p.usb.muted = true;
        p.runFor(60000);
        TEST_ASSERT_TRUE_MESSAGE(p.longestStep <= qxStepBoundMs(p.driver.transportBudgetMs()), name);
    }
}

// The demonstration of US-141: a UPS on the 0665:5161 cypress row (Legrand KEOR SP of #150,
// IPPON of #12) reaches the protocol claim and the first full walk through SET_REPORT blocks
// and interrupt IN chunks, as with nutdrv_qx
void test_cypress_reaches_the_protocol_and_first_walk(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    TEST_ASSERT_EQUAL_STRING("cypress", d.transport.c_str());
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", d.protocol.c_str());
    TEST_ASSERT_EQUAL_STRING("claimed", d.probe.c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("[Q*] Using protocol: Megatec 0.10"));
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("OL", UPSData::computeUPSStatusString(r.data).c_str());
    TEST_ASSERT_EQUAL_STRING("0665", r.get("ups.vendorid").c_str());
    TEST_ASSERT_EQUAL_STRING("5161", r.get("ups.productid").c_str());
    TEST_ASSERT_TRUE(r.driver.needsInterruptIn());
    TEST_ASSERT_TRUE(r.usb.setReports > 0);
    TEST_ASSERT_TRUE(r.usb.reads > 0);
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
    TEST_ASSERT_TRUE(r.longestStep <= qxStepBoundMs(r.driver.transportBudgetMs()));
}

void test_cypress_exchanges_in_the_export(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    bool q1Seen = false;
    for (const UsbDiagQxExchange& x : d.exchanges) {
        if (x.command != "Q1\r") continue;
        TEST_ASSERT_EQUAL_INT32(47, x.length);
        TEST_ASSERT_EQUAL('(', x.answer[0]);
        TEST_ASSERT_EQUAL('\r', x.answer.back());
        TEST_ASSERT_EQUAL_STRING("", x.error.c_str());
        q1Seen = true;
    }
    TEST_ASSERT_TRUE(q1Seen);
}

void test_cypress_step_bound_with_a_mute_ups(void) {
    Rig r("cypress", 0x0665, 0x5161);
    r.usb.muted = true;
    r.runFor(60000);
    TEST_ASSERT_TRUE(r.longestStep > 0);
    TEST_ASSERT_TRUE(r.longestStep <= qxStepBoundMs(r.driver.transportBudgetMs()));
    TEST_ASSERT_FALSE(r.driver.initialPollDone());
    // Mute while polling too
    Rig p("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(p.runUntilFirstData());
    p.usb.muted = true;
    p.runFor(60000);
    TEST_ASSERT_TRUE(p.longestStep <= qxStepBoundMs(p.driver.transportBudgetMs()));
}

void test_cypress_stray_chunk_is_dropped_before_the_next_command(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    const int discards = r.usb.discards;
    r.usb.queueChunk("(999.9 \r"); // the tail of a late answer
    r.runFor(5000);
    TEST_ASSERT_TRUE(r.usb.discards > discards);
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("OL", UPSData::computeUPSStatusString(r.data).c_str());
}

// 0665:5161 gets the drain quirk from the driver's VID/PID (upsdrv_initups() of NUT), the other
// cypress rows do not
void test_cypress_quirk_from_the_vid_pid_of_the_driver(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    bool shortRead = false;
    for (uint32_t ms : r.usb.readTimeouts) shortRead = shortRead || ms == QxCypressTransport::FLUSH_TIMEOUT_MS;
    TEST_ASSERT_TRUE(shortRead);
    Rig p("cypress", 0x06da, 0x0002);
    TEST_ASSERT_TRUE(p.runUntilFirstData());
    for (uint32_t ms : p.usb.readTimeouts) TEST_ASSERT_EQUAL_UINT32(QxCypressTransport::READ_TIMEOUT_MS, ms);
}

// Stale data the UPS sent unasked reaches the System Log once (upslogx(LOG_NOTICE) of NUT)
void test_cypress_stale_data_notice_in_the_system_log(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    r.usb.queueChunk("(999.9 \r");
    r.runFor(5000);
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] cypress: discarded 1 stale input report(s) before"));
    r.usb.queueChunk("(999.9 \r");
    r.runFor(500);
    TEST_ASSERT_EQUAL_STRING("215.0", r.get("input.voltage").c_str());
}

// Every command result reaches the host; an endpoint that keeps sending gives
// QX_USB_ERR_DESYNC, which the host turns into a device reset (QxDesyncPolicy)
void test_cypress_desync_reaches_the_host(void) {
    Rig r("cypress", 0x0665, 0x5161);
    TEST_ASSERT_TRUE(r.runUntilFirstData());
    TEST_ASSERT_TRUE(r.host.resultCount(QX_USB_ERR_DESYNC) == 0);
    TEST_ASSERT_FALSE(r.host.results.empty());
    const int sent = (int)r.usb.received().size();
    // 8 s of reports, 10 ms apart; the run stops well before they do
    for (uint32_t k = 1; k <= 800; k++) r.usb.queueChunkAt(r.usb.clock + 10 * k, "(999.9 \r");
    r.runFor(4000);
    TEST_ASSERT_TRUE(r.host.resultCount(QX_USB_ERR_DESYNC) >= 1);
    TEST_ASSERT_EQUAL(sent, (int)r.usb.received().size()); // no command went out meanwhile
    TEST_ASSERT_TRUE(r.longestStep <= qxStepBoundMs(r.driver.transportBudgetMs()));
}

// --- US-153: battery_voltage_reports_one_pack and the battery custom variables ---

namespace {

// The LA-ON-3K-SH of #165 (megatec, novendor): Q1 with the voltage of one cell, F with 72 V
// nominal (6 batteries of 12 V). The other rows as the Megatec testing table
#define LAON_ROWS                                     \
    { "F\r", "#230.0 013 072.0 50.0\r", -1 },          \
    { "I\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 }, \
    { "Q\r", "", -1 },                                 \
    { "S03\r", "", -1 },                               \
    { "C\r", "", -1 },                                 \
    { "S02R0005\r", "", -1 },                          \
    { "S.5R0000\r", "", -1 },                          \
    { "T04\r", "", -1 },                               \
    { "TL\r", "", -1 },                                \
    { "T\r", "", -1 },                                 \
    { "CT\r", "", -1 },                                \
    { nullptr, nullptr, 0 }

const QxTesting LAON_TESTING[] = {
    { "Q1\r", "(229.6 229.6 229.7 006 50.0 2.27 15.7 00000001\r", -1 },
    LAON_ROWS
};
// During the blackout of #165: 2.03 at the start
const QxTesting LAON_203_TESTING[] = {
    { "Q1\r", "(229.6 229.6 229.7 006 50.0 2.03 15.7 00000001\r", -1 },
    LAON_ROWS
};
// No multiplier of the NUT table fits 0.40 against 72 V
const QxTesting LAON_DEAD_TESTING[] = {
    { "Q1\r", "(229.6 229.6 229.7 006 50.0 0.40 15.7 00000001\r", -1 },
    LAON_ROWS
};

// The Ippon Back Basic of #184 with protocol q1: no F, so no nominal battery voltage
const QxTesting IPPON_Q1_TESTING[] = {
    { "Q1\r", "(229.6 229.6 229.7 012 50.0 13.5 30.0 00000000\r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

QxOptions laon(bool onePack) {
    QxOptions o;
    o.novendor = true;
    o.battVoltageReportsOnePack = onePack;
    return o;
}

// The #165 rig: automatic detection with novendor, the given flag
void startLaon(Rig& r, bool onePack, const QxTesting* table = LAON_TESTING) {
    r.usb.device.setTable(table, QX_MEGATEC.rejected);
    r.driver.configure("", laon(onePack));
}

// The #184 rig: protocol q1 chosen in Board Settings
void startIppon(Rig& r) {
    r.usb.device.setTable(IPPON_Q1_TESTING, QX_Q1.rejected);
    r.driver.configure("q1", QxOptions());
}

UsbDiagQx diag(Rig& r) {
    UsbDiagQx d;
    r.host.lock();
    r.driver.fillDiagnostics(d);
    r.host.unlock();
    return d;
}

} // namespace

// Flag off: the voltage of one cell and charge 0, as NUT without the flag; no line on packs
void test_one_pack_off_keeps_the_cell_voltage(void) {
    Rig r;
    startLaon(r, false);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("Megatec 0.10", r.driver.claimedProtocol());
    TEST_ASSERT_EQUAL_STRING("2.27", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("0", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(0, r.host.count("battery packs"));
    TEST_ASSERT_EQUAL(0, r.host.count("battery.packs"));
}

// Flag off: a custom battery.packs changes nothing (qx_multiply_battvolt passes the value)
void test_one_pack_off_ignores_custom_packs(void) {
    Rig r;
    r.host.battery.packs = 12;
    startLaon(r, false);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("2.27", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("0", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(0, r.host.count("battery.packs"));
}

// Flag on: 36 packs autodetected from 2.27 and 72 V, the battery voltage and charge of the
// whole battery, the packs not published (as NUT); then the blackout value 2.03.
// As upstream, the autodetected packs reach battery.voltage at the first full walk (pollfreq
// after the init): qx_initbattery() adjusts the value read at init only for known packs
void test_one_pack_autodetects_36_packs(void) {
    Rig r;
    startLaon(r, true);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] Autodetected 36 as number of battery packs [72/2.27]"));
    TEST_ASSERT_EQUAL_STRING("2.27", r.get("battery.voltage").c_str());
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("81.72", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("100", r.get("battery.charge").c_str());
    TEST_ASSERT_NULL(r.data.find("battery.packs"));

    r.usb.device.setTable(LAON_203_TESTING, QX_MEGATEC.rejected);
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("73.08", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("68", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("Autodetected"));
    TEST_ASSERT_EQUAL(0, r.usb.callsUnderLock);
}

// Flag on and battery.packs = 12 in the custom variables: no autodetection
void test_one_pack_custom_packs_skip_autodetection(void) {
    Rig r;
    r.host.battery.packs = 12;
    startLaon(r, true);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("27.24", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL_STRING("0", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] battery.packs = 12 from the custom variables: autodetection skipped"));
    TEST_ASSERT_EQUAL(0, r.host.count("Autodetected"));
}

// A value that is not valid reaches the driver as 0: autodetection, as without it
void test_one_pack_invalid_custom_packs_autodetects(void) {
    Rig r;
    r.host.battery.packs = 0;
    startLaon(r, true);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("81.72", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("Autodetected 36 as number of battery packs"));
}

// No multiplier fits: the NUT line, the value of the UPS unchanged
void test_one_pack_autodetection_impossible(void) {
    Rig r;
    startLaon(r, true, LAON_DEAD_TESTING);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] Can't autodetect number of battery packs [72/0.40]"));
    TEST_ASSERT_EQUAL_STRING("0.40", r.get("battery.voltage").c_str());
    TEST_ASSERT_EQUAL(0, r.host.count("Autodetected"));
}

// The flag switched on from Board Settings while polling: detection again, then 81.72
void test_one_pack_switched_on_while_polling(void) {
    Rig r;
    startLaon(r, false);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("2.27", r.get("battery.voltage").c_str());
    r.driver.configure("", laon(true));
    TEST_ASSERT_EQUAL(1, r.host.count(
        "[Q*] Settings changed (protocol: auto, novendor: on, battery_voltage_reports_one_pack: on): detecting the protocol again"));
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("81.72", r.get("battery.voltage").c_str());
}

// The custom values are read again at every claim: a recovery (setup()) takes the new ones
void test_one_pack_custom_packs_read_at_every_claim(void) {
    Rig r;
    r.host.battery.packs = 12;
    startLaon(r, true);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("27.24", r.get("battery.voltage").c_str());
    r.host.battery.packs = 0;
    r.driver.setup();
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    // The kept 27.24 is read again from the UPS: autodetection on 2.27, not on 27.24
    TEST_ASSERT_EQUAL(1, r.host.count("Autodetected 36 as number of battery packs [72/2.27]"));
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("81.72", r.get("battery.voltage").c_str());
}

// A restart of the driver with battery.packs = 12 kept: the value kept is not multiplied again
void test_one_pack_custom_packs_survive_a_restart(void) {
    Rig r;
    r.host.battery.packs = 12;
    startLaon(r, true);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("27.24", r.get("battery.voltage").c_str());
    r.driver.setup();
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("27.24", r.get("battery.voltage").c_str());
    r.runFor(31000);
    TEST_ASSERT_EQUAL_STRING("27.24", r.get("battery.voltage").c_str());
}

// The export: before the claim, after the autodetection, with custom packs and voltages
void test_battery_values_in_the_export(void) {
    {
        Rig r;
        startLaon(r, true);
        UsbDiagQx d = diag(r);
        TEST_ASSERT_TRUE(d.one_pack);
        TEST_ASSERT_EQUAL_STRING("none", d.packs_source.c_str());
        TEST_ASSERT_EQUAL_FLOAT(1.0f, (float)d.battery_packs);
        TEST_ASSERT_EQUAL_FLOAT(-1.0f, (float)d.volt_nominal);
        TEST_ASSERT_EQUAL_FLOAT(-1.0f, (float)d.volt_low);
        TEST_ASSERT_EQUAL_FLOAT(-1.0f, (float)d.volt_high);
        TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
        d = diag(r);
        TEST_ASSERT_EQUAL_STRING("detected", d.packs_source.c_str());
        TEST_ASSERT_EQUAL_FLOAT(36.0f, (float)d.battery_packs);
        TEST_ASSERT_EQUAL_FLOAT(72.0f, (float)d.volt_nominal);
        TEST_ASSERT_EQUAL_FLOAT(62.4f, (float)d.volt_low);
        TEST_ASSERT_EQUAL_FLOAT(78.0f, (float)d.volt_high);
        TEST_ASSERT_EQUAL(0, (int)d.battery_custom.size());
    }
    {
        Rig r;
        r.host.battery.packs = 12;
        startLaon(r, true);
        TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
        UsbDiagQx d = diag(r);
        TEST_ASSERT_EQUAL_STRING("custom", d.packs_source.c_str());
        TEST_ASSERT_EQUAL(1, (int)d.battery_custom.size());
        TEST_ASSERT_EQUAL_STRING("battery.packs", d.battery_custom[0].c_str());
    }
    {
        Rig r;
        r.host.battery.voltNom = 12;
        r.host.battery.voltLow = 10.4;
        r.host.battery.voltHigh = 13.6;
        startIppon(r);
        TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
        UsbDiagQx d = diag(r);
        TEST_ASSERT_FALSE(d.one_pack);
        // As upstream the packs are autodetected also without the flag (1 for 13.5 / 12 V):
        // they only change battery.voltage with the flag
        TEST_ASSERT_EQUAL_STRING("detected", d.packs_source.c_str());
        TEST_ASSERT_EQUAL_FLOAT(1.0f, (float)d.battery_packs);
        TEST_ASSERT_EQUAL(3, (int)d.battery_custom.size());
        TEST_ASSERT_EQUAL_STRING("battery.voltage.nominal", d.battery_custom[0].c_str());
        TEST_ASSERT_EQUAL_STRING("battery.voltage.low", d.battery_custom[1].c_str());
        TEST_ASSERT_EQUAL_STRING("battery.voltage.high", d.battery_custom[2].c_str());
        TEST_ASSERT_EQUAL_FLOAT(13.6f, (float)d.volt_high);
        // setup() forgets them until the next init
        r.driver.setup();
        d = diag(r);
        TEST_ASSERT_EQUAL(0, (int)d.battery_custom.size());
    }
}

// #184 with q1 and no custom values: no nominal, so no charge, as NUT without overrides
void test_q1_without_custom_voltages_has_no_charge(void) {
    Rig r;
    startIppon(r);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("Q1 0.08", r.driver.claimedProtocol());
    TEST_ASSERT_EQUAL_STRING("13.5", r.get("battery.voltage").c_str());
    TEST_ASSERT_NULL(r.data.find("battery.charge"));
    TEST_ASSERT_EQUAL(0, r.host.count("custom variables"));
}

// The three voltages from the custom variables: charge 97, one line, low/high not published
// by the driver (the custom variables layer of NUT Server shows them)
void test_q1_with_three_custom_voltages(void) {
    Rig r;
    r.host.battery.voltNom = 12;
    r.host.battery.voltLow = 10.4;
    r.host.battery.voltHigh = 13.6;
    startIppon(r);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("97", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] Battery voltages from the custom variables: battery.voltage.nominal = 12, "
                                      "battery.voltage.low = 10.4, battery.voltage.high = 13.6"));
    TEST_ASSERT_NULL(r.data.find("battery.voltage.low"));
    TEST_ASSERT_NULL(r.data.find("battery.voltage.high"));
    TEST_ASSERT_EQUAL(0, r.host.count("battery packs"));
}

// Only the nominal: low and high guesstimated as NUT, charge 100
void test_q1_with_custom_nominal_only(void) {
    Rig r;
    r.host.battery.voltNom = 12;
    startIppon(r);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("10.40", r.get("battery.voltage.low").c_str());
    TEST_ASSERT_EQUAL_STRING("13.00", r.get("battery.voltage.high").c_str());
    TEST_ASSERT_EQUAL_STRING("100", r.get("battery.charge").c_str());
    TEST_ASSERT_EQUAL(1, r.host.count("INFO [Q*] Battery voltages from the custom variables: battery.voltage.nominal = 12"));
}

// low >= high: no charge estimate, as NUT
void test_q1_with_low_not_below_high(void) {
    Rig r;
    r.host.battery.voltLow = 13.6;
    r.host.battery.voltHigh = 10.4;
    startIppon(r);
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_NULL(r.data.find("battery.charge"));
}

// The custom nominal wins over the one of F (Megatec: 24.0)
void test_custom_nominal_wins_over_the_ups(void) {
    Rig r;
    r.host.battery.voltNom = 12;
    TEST_ASSERT_TRUE(r.runUntilFirstData(2000));
    TEST_ASSERT_EQUAL_STRING("10.40", r.get("battery.voltage.low").c_str());
    TEST_ASSERT_EQUAL_STRING("13.00", r.get("battery.voltage.high").c_str());
}

#ifdef PIO_UNIT_TESTING
#ifndef ARDUINO
int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_core_of_the_driver_without_hid);
    RUN_TEST(test_link_backoff_skips_the_step);
    RUN_TEST(test_full_cycle_attach_detect_first_walk_values);
    RUN_TEST(test_first_data_waits_until_protocol_and_first_walk);
    RUN_TEST(test_commands_through_qxcontrol);
    RUN_TEST(test_stale_after_consecutive_failed_polls_then_reestablished);
    RUN_TEST(test_poll_step_stays_within_the_bound_with_a_mute_ups);
    RUN_TEST(test_not_supported_when_no_protocol_claims);
    RUN_TEST(test_detection_time_includes_the_claiming_commands);
    RUN_TEST(test_diagnostics_keep_the_last_20_exchanges);
    RUN_TEST(test_exchange_log_ring_drops_the_oldest);
    RUN_TEST(test_setup_after_a_recovery_probes_again_and_keeps_the_values);
    RUN_TEST(test_custom_nominal_gives_realpower_on_qx);
    RUN_TEST(test_no_nominal_no_realpower_on_qx);
    RUN_TEST(test_transports_of_the_registry_rows);
    RUN_TEST(test_deadline_of_the_command_is_set_and_cleared);
    RUN_TEST(test_protocol_change_drops_the_previous_values);
    RUN_TEST(test_init_recovers_after_an_answer_with_the_output_off);
    RUN_TEST(test_restarted_driver_recovers_by_the_second_init);
    RUN_TEST(test_failed_init_leaves_no_old_values);
    RUN_TEST(test_init_that_keeps_failing_is_tried_every_30_s);
    RUN_TEST(test_configure_before_start_keeps_data);
    RUN_TEST(test_configure_restarts_detection);
    RUN_TEST(test_configure_back_to_automatic);
    RUN_TEST(test_hunnox_with_novendor_reaches_the_first_walk);
    RUN_TEST(test_hunnox_without_novendor_is_not_claimed);
    RUN_TEST(test_hunnox_with_a_broken_langid_list_switches_to_langid_fix);
    RUN_TEST(test_hunnox_with_a_good_langid_list_keeps_the_simple_read);
    RUN_TEST(test_krauler_family_reaches_the_protocol_and_first_walk);
    RUN_TEST(test_krauler_exchanges_in_the_export);
    RUN_TEST(test_krauler_family_step_bound_with_a_mute_ups);
    RUN_TEST(test_cypress_reaches_the_protocol_and_first_walk);
    RUN_TEST(test_cypress_exchanges_in_the_export);
    RUN_TEST(test_cypress_step_bound_with_a_mute_ups);
    RUN_TEST(test_cypress_stray_chunk_is_dropped_before_the_next_command);
    RUN_TEST(test_cypress_quirk_from_the_vid_pid_of_the_driver);
    RUN_TEST(test_cypress_stale_data_notice_in_the_system_log);
    RUN_TEST(test_cypress_desync_reaches_the_host);
    RUN_TEST(test_one_pack_off_keeps_the_cell_voltage);
    RUN_TEST(test_one_pack_off_ignores_custom_packs);
    RUN_TEST(test_one_pack_autodetects_36_packs);
    RUN_TEST(test_one_pack_custom_packs_skip_autodetection);
    RUN_TEST(test_one_pack_invalid_custom_packs_autodetects);
    RUN_TEST(test_one_pack_autodetection_impossible);
    RUN_TEST(test_one_pack_switched_on_while_polling);
    RUN_TEST(test_one_pack_custom_packs_read_at_every_claim);
    RUN_TEST(test_one_pack_custom_packs_survive_a_restart);
    RUN_TEST(test_battery_values_in_the_export);
    RUN_TEST(test_q1_without_custom_voltages_has_no_charge);
    RUN_TEST(test_q1_with_three_custom_voltages);
    RUN_TEST(test_q1_with_custom_nominal_only);
    RUN_TEST(test_q1_with_low_not_below_high);
    RUN_TEST(test_custom_nominal_wins_over_the_ups);
    return UNITY_END();
}
#endif
#endif
