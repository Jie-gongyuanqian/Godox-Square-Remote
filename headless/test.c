// Host-only V24.1 state projection. No serial, GPIO or RF access.
#include <assert.h>
#include "v24.h"

static void run(View *v, const char *cmd) {
    const char *err = v24_project(v, cmd, true);
    if (err) fprintf(stderr, "%s -> %s\n", cmd, err);
    assert(!err);
}

int main(void) {
    View v = {.cfg = factory};
    Profile parsed;
    char json[CFG_SIZE], cmd[CMD_SIZE];
    assert(valid_profile(&factory) && factory.ch == 10 && factory.id == 7);
    assert(factory.usb && !factory.idle && factory.active == 3 && factory.live.on == 3);
    assert(factory.x == 1 && !factory.basic);
    dump_cfg(&factory, json);
    assert(parse_cfg(json, &parsed) && !memcmp(&parsed, &factory, sizeof parsed));
    parsed.ch = 11;
    dump_cfg(&parsed, json);
    snprintf(cmd, sizeof cmd, "config put %s", json);
    run(&v, cmd);
    assert(v.cfg.ch == 11 && v.cfg.id == 7);
    parsed.usb = 0;
    dump_cfg(&parsed, json);
    snprintf(cmd, sizeof cmd, "config replace %s", json);
    const char *err = v24_project(&v, cmd, true);
    assert(err && !strcmp(err, "USB_REQUIRED") && v.cfg.usb);
    run(&v, "set A X 1/1024");
    run(&v, "set B S 1/256");
    run(&v, "hss on");
    assert(v.cfg.hss && v.cfg.live.p[0] == 40);
    run(&v, "hss off");
    assert(!v.cfg.hss && v.cfg.live.p[0] == 100 && v.cfg.live.p[1] == 80);
    run(&v, "solo A");
    assert(operating(&v).live.on == 1);
    run(&v, "solo off");
    assert(operating(&v).live.on == 3);
    run(&v, "set preset 4");
    run(&v, "sync");
    assert(v.cfg.ch == 11 && v.cfg.id == 7 && v.cfg.live.on == 15);
    puts("PASS USB defaults, profile import, address, minimum power, HSS, SOLO, P4 and SYNC");
}
