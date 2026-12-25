// SPDX-License-Identifier: GPL-3.0-or-later
// Host test. No wireless driver, device, key or BLE API is linked.
#include <assert.h>
#include <stdint.h>
static int64_t fake_time;
static int64_t esp_timer_get_time(void) { return fake_time; }
#include "engine.h"
static void reset(void) {
    Stored s = {.cfg = factory, .version = 1};
    s.cfg.ch = 11;
    s.cfg.step = 10;
    assert(valid_record(&s));
    load_record(s);
    plan = (Plan){0};
}
static void success(const char *cmd, int count) {
    const char *err = execute(cmd);
    if (err)
        fprintf(stderr, "%s: %s\n", cmd, err);
    if (plan.count != count)
        fprintf(stderr, "%s frames %d expected %d\n", cmd, plan.count, count);
    assert(!err && plan.count == count);
    if (strncmp(cmd, "test ", 5))
        for (int i = 0; i < count; i++)
            assert(plan.pulses[i].frame.kind == 0xa9);
    Stored s = record();
    assert(valid_record(&s));
    finish(true);
}
static void power(const char *cmd, int count) {
    assert(!project(cmd, fake_time));
    assert(!flush_plan() && plan.count == count);
    for (int i = 0; i < count; i++)
        assert(plan.pulses[i].frame.kind == 0xa9);
    finish(true);
}
#define FAIL(call, error)                                                                          \
    do {                                                                                           \
        const char *e = (call);                                                                    \
        assert(e && !strcmp(e, error));                                                            \
    } while (0)
static void test_channels(void) {
    static uint32_t samples[TX_MAX_SAMPLES];
    uint8_t bitstream[97];
    tx_frame_t frame = {.kind = 0xa9, .payload = 0x0abc3c};
    for (int channel = 1; channel <= 32; ++channel) {
        tx_rf_t rf;
        assert(!tx_rf(channel, 0, &rf));
        assert(rf.phy >= 1 && rf.phy <= 13);
        for (int id = 0; id <= 99; ++id) {
            assert(tx_encode(id, frame, bitstream) == 97);
            if (id == 0 || id == 7 || id == 99)
                assert(tx_wave(id, frame, rf.offset_hz, samples, TX_MAX_SAMPLES) > 0);
        }
    }
    puts("PASS: CH 1-32 and ID 0-99 offline encoding.");
}
int main(void) {
    test_channels();
    reset();
    Request r;
    char *json =
        "{\"n\":2147483647,\"cmd\":\"set A - 1/32\",\"mac\":\"0123456789abcdef0123456789abcdef\"}";
    assert(parse_request(json, &r) && r.n == 2147483647 && !strcmp(r.cmd, "set A - 1/32"));
    char buf[SNAP_SIZE];
    for (int i = 0; i < strlen(json); i++) {
        memcpy(buf, json, i);
        buf[i] = 0;
        assert(!parse_request(buf, &r));
    }
    assert(!parse_request(
        "{\"n\":0,\"cmd\":\"state\",\"mac\":\"0123456789abcdef0123456789abcdef\"}", &r));
    assert(!parse_request(
        "{\"n\":2147483648,\"cmd\":\"test A\",\"mac\":\"0123456789abcdef0123456789abcdef\"}", &r));
    FAIL(execute("test all"), "BAD_COMMAND");
    FAIL(execute("config put {}"), "BAD_COMMAND");
    FAIL(execute("set apply"), "BAD_COMMAND");
    FAIL(execute("pref factory"), "BAD_COMMAND");
    FAIL(execute("addr 33 0"), "ADDRESS");
    FAIL(execute("addr 11 100"), "ADDRESS");
    FAIL(execute("addr 0 1"), "ADDRESS");
    success("addr 1 0", 0);
    assert(st.cfg.ch == 1 && !st.cfg.id);
    success("addr 32 99", 0);
    assert(st.cfg.ch == 32 && st.cfg.id == 99);
    success("addr 11 7", 0);
    success("select B", 0);
    FAIL(execute("select D"), "GROUP");
    assert(!project("set A - 1/64+0.3", 0));
    assert(st.cfg.live.p[0] == 57 && !plan.count);
    assert(!project("set A - 1/32", 50000));
    assert(st.cfg.live.p[0] == 50 && deadline == 150000 && !plan.count);
    assert(!project("set B - 1/32", 85000));
    assert(changed == 3 && deadline == 185000);
    FAIL(project("set D - 1/32", 88000), "GROUP");
    FAIL(execute("sync"), "BUSY");
    assert(!flush_plan() && plan.count == 6 && plan.pulses[1].frame.payload == 0x0abc32 &&
           plan.pulses[4].frame.payload == 0x0bbc32);
    finish(false);
    assert(st.cfg.live.p[0] == 60 && st.cfg.live.p[1] == 60 && selected == 1 && !changed);
    success("step 0.1", 0);
    power("set B - +", 3);
    assert(st.cfg.live.p[1] == 59);
    power("set A - +", 3);
    assert(st.cfg.live.p[0] == 57);
    success("step 0.3", 0);
    power("set A - +", 3);
    assert(st.cfg.live.p[0] == 53);
    success("step 1.0", 0);
    power("set A - 1/1024", 3);
    assert(st.cfg.live.p[0] == 100);
    success("mode A OFF", 2);
    assert(st.cfg.live.on == 2 && st.cfg.live.p[0] == 100 &&
           plan.pulses[0].frame.payload == 0x0abcff);
    FAIL(project("set A - +", 0), "OFF");
    power("set link +", 3);
    assert(st.cfg.live.p[0] == 100 && st.cfg.live.p[1] == 49);
    success("mode A M", 3);
    assert(st.cfg.live.p[0] == 100 && st.cfg.live.on == 3);
    success("hss on", 7);
    assert(st.cfg.pre_hss_power[0] == 100 && st.cfg.live.p[0] == 40 &&
           plan.pulses[6].frame.payload == 0x50b301);
    FAIL(project("set A - -", 0), "HSS_LIMIT");
    FAIL(project("set A - 1/32", 0), "HSS_LIMIT");
    FAIL(execute("addr 20 1"), "BUSY_MODE");
    FAIL(execute("group A type L"), "HSS_PROFILE");
    success("hss on", 7);
    success("config save 1", 0);
    Stored h = record();
    reset();
    load_record(h);
    success("hss off", 7);
    assert(st.cfg.live.p[0] == 100 && plan.pulses[0].frame.payload == 0x50b300);
    success("set preset 1", 7);
    assert(st.cfg.hss && st.cfg.live.p[0] == 40);
    reset();
    success("group C add L", 0);
    success("group D add S", 0);
    assert(st.cfg.active == 15 && st.cfg.live.on == 3);
    success("group C role 4", 0);
    success("group D type S", 0);
    power("set C - 1/128", 3);
    power("set D - 1/256", 3);
    FAIL(project("set C - 1/256", 0), "LIMIT");
    assert(st.cfg.live.on == 15);
    power("set link +", 12);
    assert(!memcmp(st.cfg.live.p, (uint8_t[]){50, 50, 60, 70}, 4));
    power("set link -", 12);
    success("sync", 13);
    success("solo C", 10);
    assert(st.solo == 4 && st.cfg.live.on == 15 && st.audition.on == 4);
    FAIL(project("set link +", 0), "SOLO_ACTIVE");
    FAIL(project("set A - +", 0), "SOLO_ACTIVE");
    power("set C - +", 3);
    assert(st.audition.p[2] == 60 && st.cfg.live.p[2] == 70);
    success("config save 4", 0);
    Stored solo = record();
    success("solo off", 13);
    assert(!st.solo && st.cfg.live.p[2] == 70);
    reset();
    load_record(solo);
    assert(!st.solo && st.cfg.live.on == 15 && st.cfg.slot[3].on == 4);
    success("set preset 4", 10);
    assert(st.cfg.live.on == 4 && st.cfg.live.p[2] == 60 && selected == 2);
    success("group D remove", 1);
    assert(st.cfg.active == 7);
    reset();
    for (int i = 0; i < 4; i++) {
        char cmd[32];
        snprintf(cmd, sizeof cmd, "set preset %d", i + 1);
        success(cmd, i ? 1 + 3 * (i + 1) : 6);
        assert(st.cfg.live.on == (1 << (i + 1)) - 1);
        snprintf(cmd, sizeof cmd, "config save %d", i + 1);
        success(cmd, 0);
    }
    success("test B", 19);
    assert(plan.pulses[9].frame.kind == 0xd5 && plan.pulses[9].frame.payload == 9);
    FAIL(execute("test B"), "COOLDOWN");
    fake_time += 4000000;
    success("test A", 19);
    Stored broken = record();
    broken.version++;
    assert(!valid_record(&broken));
    broken = record();
    broken.cfg.ch = 0;
    assert(!valid_record(&broken));
    Receipt rec = {.rev = UINT32_MAX,
                   .frames = 32,
                   .phase = "preview",
                   .error = "PROFILE_CONFLICT",
                   .ack = "0000000000000000"};
    memset(&st.cfg, 100, sizeof st.cfg);
    st.cfg.ch = 32;
    st.cfg.id = 99;
    st.cfg.step = 10;
    st.cfg.hss = 1;
    st.cfg.active = 15;
    st.cfg.x = 15;
    st.cfg.live.on = 15;
    st.solo = 8;
    st.audition = st.cfg.live;
    for (int i = 0; i < 4; i++) {
        st.cfg.slot[i].on = 15;
        st.cfg.slot_active[i] = 15;
        st.cfg.role[i] = 4;
    }
    int n = snapshot(buf, sizeof buf, "000000000000000000000000", 2147483647, &rec);
    printf("Long snapshot including signature: %d bytes\n", n + 41);
    assert(n > 0 && n + 42 < SNAP_SIZE);
    reset();
    rec = (Receipt){.phase = "boot", .error = ""};
    assert(snapshot(buf, sizeof buf, "000000000000000000000000", 0, &rec));
    printf("%s", buf);
    puts("PASS: parser, A-D, burst, undo, masks, SOLO/ALL, P1-P4, HSS, limits, mock trigger and "
         "records.");
}
