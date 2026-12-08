#include <unity.h>
#include <string.h>
#include <string>
#include <vector>
#include "LogFanout.h"

// Log fan-out (issue #69): boot hold, per-output level and rate limit, summary lines

class FakeOutput : public ILogOutput {
public:
    explicit FakeOutput(const char* n, const char* t = "[FAKE1]") : _name(n), _tag(t) {}
    const char* name() const override { return _name; }
    const char* tag() const override { return _tag; }
    bool enabled() const override { return is_enabled; }
    bool wanted() const override { return wanted_override < 0 ? is_enabled : wanted_override != 0; }
    void poll(uint32_t) override { polls++; }
    bool ready() const override { return is_ready; }
    bool deliver(const LogRecord& r) override {
        lines.push_back(std::string(r.msg));
        ids.push_back(r.id);
        return accept;
    }

    bool is_enabled = true;
    bool is_ready = true;
    bool accept = true;
    // -1: wanted() follows enabled(); 0 or 1: a pending settings change decides
    int wanted_override = -1;
    int polls = 0;
    std::vector<std::string> lines;
    std::vector<uint32_t> ids;
    void setEnabledAt(uint32_t t) { _enabled_at = t; }

private:
    const char* _name;
    const char* _tag;
};

static LogRecord rec(LogLevel level, const char* msg, bool notice = false, uint32_t id = 1) {
    LogRecord r;
    r.id = id;
    r.uptime_ms = 0;
    r.level = level;
    r.notice = notice;
    strncpy(r.msg, msg, sizeof(r.msg) - 1);
    r.msg[sizeof(r.msg) - 1] = '\0';
    return r;
}

void setUp(void) {}
void tearDown(void) {}

void test_each_output_has_its_own_level(void) {
    LogFanout f;
    FakeOutput a("syslog"), b("mqtt");
    a.filter().configure(LogLevel::INFO, 10);
    b.filter().configure(LogLevel::ERROR, 10);
    f.add(&a);
    f.add(&b);
    f.deliver(rec(LogLevel::INFO, "info"), 1000);
    f.deliver(rec(LogLevel::ERROR, "error"), 1000);
    TEST_ASSERT_EQUAL(2, (int)a.lines.size());
    TEST_ASSERT_EQUAL(1, (int)b.lines.size());
    TEST_ASSERT_EQUAL_STRING("error", b.lines[0].c_str());
    TEST_ASSERT_EQUAL_UINT32(2, a.stats().sent);
    TEST_ASSERT_EQUAL_UINT32(1, b.stats().sent);
}

void test_disabled_output_gets_nothing_and_does_not_hold(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_enabled = false;
    a.is_ready = false;
    f.add(&a);
    TEST_ASSERT_FALSE(f.shouldHold(0));
    f.deliver(rec(LogLevel::ERROR, "x"), 0);
    TEST_ASSERT_EQUAL(0, (int)a.lines.size());
    TEST_ASSERT_EQUAL_UINT32(0, a.stats().not_ready);
}

void test_boot_lines_are_held_until_the_network_is_up(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_ready = false;
    f.add(&a);
    TEST_ASSERT_TRUE(f.shouldHold(5000));
    a.is_ready = true;
    TEST_ASSERT_FALSE(f.shouldHold(5000));
}

void test_hold_ends_after_one_minute_then_lines_are_dropped(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_ready = false;
    f.add(&a);
    TEST_ASSERT_FALSE(f.shouldHold(LogFanout::HOLD_MS));
    f.deliver(rec(LogLevel::WARN, "lost"), LogFanout::HOLD_MS);
    TEST_ASSERT_EQUAL(0, (int)a.lines.size());
    TEST_ASSERT_EQUAL_UINT32(1, a.stats().not_ready);
}

void test_rate_limit_then_one_summary_line(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.filter().configure(LogLevel::INFO, 1);  // burst 20
    f.add(&a);
    for (int i = 0; i < 25; i++) f.deliver(rec(LogLevel::ERROR, "burst"), 0);
    TEST_ASSERT_EQUAL(20, (int)a.lines.size());
    TEST_ASSERT_EQUAL_UINT32(5, a.stats().rate_limited);

    // One second later one token is back: the summary goes first, then the line
    f.deliver(rec(LogLevel::INFO, "next"), 1000);
    TEST_ASSERT_EQUAL(22, (int)a.lines.size());
    TEST_ASSERT_EQUAL_STRING("[LOG] 5 lines not sent (rate limit 1/s)", a.lines[20].c_str());
    TEST_ASSERT_EQUAL_STRING("next", a.lines[21].c_str());
}

// The summary is not a System Log line: id 0. The line after it keeps its own id (US-168)
void test_summary_line_has_no_system_log_id(void) {
    LogFanout f;
    FakeOutput a("mqtt");
    a.filter().configure(LogLevel::INFO, 1);  // burst 20
    f.add(&a);
    for (int i = 0; i < 21; i++) f.deliver(rec(LogLevel::ERROR, "burst", false, 100 + i), 0);
    f.deliver(rec(LogLevel::INFO, "next", false, 500), 1000);
    TEST_ASSERT_EQUAL(22, (int)a.ids.size());
    TEST_ASSERT_EQUAL_UINT32(100, a.ids[0]);
    TEST_ASSERT_EQUAL_UINT32(0, a.ids[20]);
    TEST_ASSERT_EQUAL_UINT32(500, a.ids[21]);
}

void test_transport_failures_are_counted(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.accept = false;
    f.add(&a);
    f.deliver(rec(LogLevel::INFO, "x"), 0);
    TEST_ASSERT_EQUAL_UINT32(0, a.stats().sent);
    TEST_ASSERT_EQUAL_UINT32(1, a.stats().failed);
}

void test_poll_reaches_every_output_and_the_limit_of_outputs(void) {
    LogFanout f;
    FakeOutput o1("1"), o2("2"), o3("3"), o4("4"), o5("5");
    TEST_ASSERT_TRUE(f.add(&o1));
    TEST_ASSERT_TRUE(f.add(&o2));
    TEST_ASSERT_TRUE(f.add(&o3));
    TEST_ASSERT_TRUE(f.add(&o4));
    TEST_ASSERT_FALSE(f.add(&o5));
    TEST_ASSERT_FALSE(f.add(nullptr));
    f.poll(0);
    TEST_ASSERT_EQUAL(1, o1.polls);
    TEST_ASSERT_EQUAL(1, o4.polls);
    TEST_ASSERT_EQUAL(0, o5.polls);
}

void test_lines_are_held_after_enabling_from_the_web_ui(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_ready = false;
    a.setEnabledAt(600000);  // enabled ten minutes after the boot
    f.add(&a);
    TEST_ASSERT_TRUE(f.shouldHold(600000 + 5000));
    TEST_ASSERT_FALSE(f.shouldHold(600000 + LogFanout::HOLD_MS));
}

void test_notice_skips_level_and_rate_limit(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.filter().configure(LogLevel::ERROR, 1);  // burst 20
    f.add(&a);
    for (int i = 0; i < 25; i++) f.deliver(rec(LogLevel::ERROR, "burst"), 0);
    TEST_ASSERT_EQUAL(20, (int)a.lines.size());
    // An INFO notice in the middle of the burst: below the level and over the limit, sent
    f.deliver(rec(LogLevel::INFO, "[SYSLOG] Settings changed by 'admin': minimum level INFO -> ERROR", true), 0);
    TEST_ASSERT_EQUAL(21, (int)a.lines.size());
    TEST_ASSERT_EQUAL_STRING("[SYSLOG] Settings changed by 'admin': minimum level INFO -> ERROR", a.lines[20].c_str());
    // It does not use a token, nor report the refused lines
    TEST_ASSERT_EQUAL_UINT32(5, a.filter().pendingSuppressed());
}

void test_notice_still_needs_an_enabled_and_ready_output(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_enabled = false;
    f.add(&a);
    f.deliver(rec(LogLevel::INFO, "n", true), 0);
    TEST_ASSERT_EQUAL(0, (int)a.lines.size());
    a.is_enabled = true;
    a.is_ready = false;
    f.deliver(rec(LogLevel::INFO, "n", true), LogFanout::HOLD_MS);
    TEST_ASSERT_EQUAL(0, (int)a.lines.size());
    TEST_ASSERT_EQUAL_UINT32(1, a.stats().not_ready);
}

void test_hold_when_enabled_just_after_now(void) {
    // The log task reads "now", then poll() enables the output a few ms later
    LogFanout f;
    FakeOutput a("syslog");
    a.is_ready = false;
    a.setEnabledAt(1205);
    f.add(&a);
    TEST_ASSERT_TRUE(f.shouldHold(1204));
    TEST_ASSERT_TRUE(f.shouldHold(1205 + LogFanout::HOLD_MS - 1));
    TEST_ASSERT_FALSE(f.shouldHold(1205 + LogFanout::HOLD_MS));
}

// ADR 0012: the lines an output writes about itself stay local to it

static void assert_no_stats(const FakeOutput& o) {
    TEST_ASSERT_EQUAL_UINT32(0, o.stats().sent);
    TEST_ASSERT_EQUAL_UINT32(0, o.stats().failed);
    TEST_ASSERT_EQUAL_UINT32(0, o.stats().rate_limited);
    TEST_ASSERT_EQUAL_UINT32(0, o.stats().not_ready);
}

void test_own_line_is_not_sent_back_to_the_same_output(void) {
    LogFanout f;
    FakeOutput a("syslog", "[FAKE1]"), b("mqtt", "[FAKE2]");
    f.add(&a);
    f.add(&b);
    f.deliver(rec(LogLevel::WARN, "[FAKE1] x"), 0);
    TEST_ASSERT_EQUAL(0, (int)a.lines.size());
    assert_no_stats(a);
    // The other output still gets it
    TEST_ASSERT_EQUAL(1, (int)b.lines.size());
    TEST_ASSERT_EQUAL_STRING("[FAKE1] x", b.lines[0].c_str());
    TEST_ASSERT_EQUAL_UINT32(1, b.stats().sent);
}

// The two real outputs (US-168): syslog gets the [MQTT] lines, MQTT gets the [SYSLOG] ones
void test_syslog_and_mqtt_exchange_their_own_lines(void) {
    LogFanout f;
    FakeOutput syslog("syslog", "[SYSLOG]"), mqtt("mqtt", "[MQTT]");
    f.add(&syslog);
    f.add(&mqtt);
    f.deliver(rec(LogLevel::WARN, "[MQTT] Cannot connect to 192.168.1.10:1883: Broker unreachable"), 0);
    f.deliver(rec(LogLevel::WARN, "[SYSLOG] Send to 192.168.1.20:514 failed"), 0);
    TEST_ASSERT_EQUAL(1, (int)syslog.lines.size());
    TEST_ASSERT_EQUAL_STRING("[MQTT] Cannot connect to 192.168.1.10:1883: Broker unreachable", syslog.lines[0].c_str());
    TEST_ASSERT_EQUAL(1, (int)mqtt.lines.size());
    TEST_ASSERT_EQUAL_STRING("[SYSLOG] Send to 192.168.1.20:514 failed", mqtt.lines[0].c_str());
}

void test_own_line_is_not_counted_while_the_output_is_not_ready(void) {
    LogFanout f;
    FakeOutput a("syslog", "[FAKE1]");
    a.is_ready = false;
    f.add(&a);
    f.deliver(rec(LogLevel::ERROR, "[FAKE1] host not resolved"), LogFanout::HOLD_MS);
    assert_no_stats(a);
}

void test_own_notice_is_still_delivered(void) {
    LogFanout f;
    FakeOutput a("syslog", "[FAKE1]");
    f.add(&a);
    f.deliver(rec(LogLevel::INFO, "[FAKE1] x", true), 0);
    TEST_ASSERT_EQUAL(1, (int)a.lines.size());
    TEST_ASSERT_EQUAL_STRING("[FAKE1] x", a.lines[0].c_str());
    TEST_ASSERT_EQUAL_UINT32(1, a.stats().sent);
}

void test_line_with_another_prefix_is_delivered(void) {
    LogFanout f;
    FakeOutput a("syslog", "[FAKE1]");
    f.add(&a);
    f.deliver(rec(LogLevel::INFO, "[FAKE] x"), 0);
    TEST_ASSERT_EQUAL(1, (int)a.lines.size());
    TEST_ASSERT_EQUAL_STRING("[FAKE] x", a.lines[0].c_str());
}

// US-151: the queue and the log task exist only while an output wants them

void test_no_outputs_are_not_wanted(void) {
    LogFanout f;
    TEST_ASSERT_FALSE(f.anyWanted());
}

void test_disabled_output_is_not_wanted(void) {
    LogFanout f;
    FakeOutput a("syslog");
    a.is_enabled = false;
    f.add(&a);
    TEST_ASSERT_FALSE(f.anyWanted());
}

void test_enabled_output_is_wanted(void) {
    LogFanout f;
    FakeOutput a("syslog");
    f.add(&a);
    TEST_ASSERT_TRUE(f.anyWanted());
}

void test_pending_change_keeps_the_output_wanted(void) {
    // Turned on from the Web UI, not applied by poll() yet
    LogFanout f;
    FakeOutput a("syslog");
    a.is_enabled = false;
    a.wanted_override = 1;
    f.add(&a);
    TEST_ASSERT_TRUE(f.anyWanted());
}

void test_one_wanted_output_is_enough(void) {
    LogFanout f;
    FakeOutput a("syslog", "[FAKE1]"), b("mqtt", "[FAKE2]");
    a.is_enabled = false;
    f.add(&a);
    f.add(&b);
    TEST_ASSERT_TRUE(f.anyWanted());
    b.is_enabled = false;
    TEST_ASSERT_FALSE(f.anyWanted());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_each_output_has_its_own_level);
    RUN_TEST(test_disabled_output_gets_nothing_and_does_not_hold);
    RUN_TEST(test_boot_lines_are_held_until_the_network_is_up);
    RUN_TEST(test_hold_ends_after_one_minute_then_lines_are_dropped);
    RUN_TEST(test_rate_limit_then_one_summary_line);
    RUN_TEST(test_transport_failures_are_counted);
    RUN_TEST(test_poll_reaches_every_output_and_the_limit_of_outputs);
    RUN_TEST(test_lines_are_held_after_enabling_from_the_web_ui);
    RUN_TEST(test_notice_skips_level_and_rate_limit);
    RUN_TEST(test_notice_still_needs_an_enabled_and_ready_output);
    RUN_TEST(test_hold_when_enabled_just_after_now);
    RUN_TEST(test_own_line_is_not_sent_back_to_the_same_output);
    RUN_TEST(test_syslog_and_mqtt_exchange_their_own_lines);
    RUN_TEST(test_own_line_is_not_counted_while_the_output_is_not_ready);
    RUN_TEST(test_own_notice_is_still_delivered);
    RUN_TEST(test_line_with_another_prefix_is_delivered);
    RUN_TEST(test_no_outputs_are_not_wanted);
    RUN_TEST(test_disabled_output_is_not_wanted);
    RUN_TEST(test_enabled_output_is_wanted);
    RUN_TEST(test_pending_change_keeps_the_output_wanted);
    RUN_TEST(test_one_wanted_output_is_enough);
    RUN_TEST(test_summary_line_has_no_system_log_id);
    return UNITY_END();
}
