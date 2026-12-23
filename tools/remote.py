#!/usr/bin/env python3
"""V24 USB / Square Light client. Never retry an unacknowledged mutation."""

import argparse
import contextlib
import http.client
import io
import json
import os
from pathlib import Path
import socket
import re
import sys
import time
import zlib

APP_DATA = Path.home() / "Library/Application Support/SquareLight"
TOKEN = APP_DATA / "token"


def power(p):
    q, r = divmod(p, 10)
    return "1/" + str(2 ** (q + bool(r))) + ("" if not r else "+0." + str(10 - r))


def describe(cfg):
    mask, *v = cfg["live"]
    return {
        g: dict(
            profile="X"
            if cfg["x"] & (1 << i)
            else "L"
            if cfg.get("basic", 0) & (1 << i)
            else "S",
            on=bool(mask & (1 << i)),
            power=power(v[i]),
            role=cfg.get("roles", [0] * 4)[i],
        )
        for i, g in enumerate("ABCD")
        if cfg.get("active", (1 << cfg["n"]) - 1) & (1 << i)
    }


def compact(d):
    basic = ("v", "ch", "id", "n", "x", "idle", "live", "presets")
    more = ("step_ev", "hss_enabled", "groups", "pre_hss_power")
    new = (
        ("active", "basic", "roles", "brightness", "usb")
        if isinstance(d, dict) and d.get("v") in (23, 24)
        else ()
    )
    if new and d.get("v") == 24:
        new += ("preset_active", "preset_hss")
    if (
        not isinstance(d, dict)
        or not set(basic) <= d.keys()
        or set(d) - set(basic + more + new)
    ):
        raise ValueError("config keys")
    cfg = {k: d[k] for k in basic}
    if d["v"] in (22, 23, 24):
        step = d.get("step_ev", 0.3)
        if type(step) not in (float, int) or step not in (0.1, 0.3, 1.0):
            raise ValueError("step_ev")
        if type(d.get("hss_enabled", False)) != bool:
            raise ValueError("hss_enabled")
        if type(d["n"]) != int or d["n"] not in ((1, 2, 3, 4) if new else (2, 3, 4)):
            raise ValueError("n")
        cfg["step_ev"] = float(step)
        cfg["hss_enabled"] = d.get("hss_enabled", False)
        ngroup = 4 if new else d["n"]
        groups = d.get("groups", [{} for _ in range(ngroup)])
        if type(groups) != list or len(groups) != ngroup:
            raise ValueError("groups")
        cfg["groups"] = []
        for i, o in enumerate(groups):
            if not isinstance(o, dict) or set(o) - {"muted"}:
                raise ValueError("group")
            muted = not bool(d["live"][0] & (1 << i))
            if o.get("muted", muted) is not muted:
                raise ValueError("groups.muted conflicts with live")
            cfg["groups"].append(dict(muted=muted))
        cfg["pre_hss_power"] = d.get("pre_hss_power")
        if new:
            if not set(new) <= d.keys():
                raise ValueError("missing V24 keys")
            cfg.update((k, d[k]) for k in new)
    elif d["v"] != 21 or set(d) != set(basic):
        raise ValueError("expected V21 through V24")
    return json.dumps(cfg, separators=(",", ":"), allow_nan=False)


def unique(pairs):
    if len(dict(pairs)) != len(pairs):
        raise ValueError("duplicate key")
    return dict(pairs)


def checksum(text):
    return f"{zlib.crc32(text.encode('ascii')):08x}"


def decode_reply(body):
    prefix, sep, suffix = body.rpartition(',"crc":')
    if not sep or suffix != '"' + checksum(prefix + "}") + '"}':
        raise ValueError("incomplete USB reply, check state before any further send")
    return json.loads(body, object_pairs_hook=unique)


def verify_tx(d, details):
    """Return ordered RF words. Only a CRC-checked receipt may fill gaps in debug output."""
    count = d["frames"]
    if not 0 <= count <= 32:
        raise ValueError("invalid TX count")
    cfg = d["cfg"]
    if "tx" in d:
        raw = d["tx"]
        if len(raw) != count * 8 or any(c not in "0123456789ABCDEF" for c in raw):
            raise ValueError("invalid TX receipt")
        words = [raw[i : i + 8] for i in range(0, len(raw), 8)]
        if any(w != "D5000009" and not w.startswith("A9") for w in words):
            raise ValueError("unknown packet")
    elif count != len(details):
        raise RuntimeError("incomplete TX log; verify display")
    else:
        words = []
    prefix = "AAAAAAAA" + 2 * f"{50024 // (cfg['id'] + 1):04X}"
    prev = -1
    for item in details:
        idx = item["idx"]
        if (
            not prev < idx < count
            or item["rc"]
            or (item["seq"], item["ch"], item["id"]) != (d["seq"], cfg["ch"], cfg["id"])
            or not item["hex"].startswith(prefix)
        ):
            raise RuntimeError("inconsistent TX log")
        prev = idx
        word = item["hex"][16:]
        if word == "D509":
            word = "D5000009"
        if "tx" not in d:
            words.append(word)
        elif word != words[idx]:
            raise RuntimeError("TX receipt mismatch")
    return words


class Client:
    def __init__(self, dev, log):
        self.s = dev
        self.log = log
        self.seq = (
            int(
                time.clock_gettime(time.CLOCK_UPTIME_RAW) * 1000
                if hasattr(time, "CLOCK_UPTIME_RAW")
                else time.monotonic() * 1000
            )
            % 800000000
        )
        self.frames = []
        self.packets = []

    def call(self, cmd, expect=""):
        self.seq += 1
        line = f"@V24 {self.seq} {cmd}"
        if (
            not line.isascii()
            or len(line) + 10 >= 736
            or any(ord(c) < 32 for c in line)
        ):
            raise ValueError("command format")
        line += " *" + checksum(line)
        self.log.write(f"{time.time()} {line}\n")
        self.log.flush()
        self.s.write((line + "\n").encode())
        end = time.monotonic() + 9
        self.frames = []
        self.packets = []
        while time.monotonic() < end:
            s = self.s.readline().decode(errors="replace").strip()
            if not s:
                continue
            self.log.write(f"{time.time()} {s}\n")
            self.log.flush()
            if s.startswith('@TXRF {"seq":' + str(self.seq) + ","):
                d = json.loads(s[6:])
                if d["seq"] == self.seq:
                    self.frames.append(d)
            if not s.startswith('@V24R {"seq":' + str(self.seq) + ","):
                continue
            d = decode_reply(s.split(" ", 1)[1])
            if d["seq"] != self.seq:
                continue
            if d["err"] != expect or bool(d["ok"]) == bool(expect):
                raise RuntimeError(d)
            self.packets = verify_tx(d, self.frames)
            if self.packets.count("D5000009") != int(
                not expect and cmd.startswith("test ")
            ):
                raise RuntimeError("unexpected trigger count")
            local = (
                cmd in ("state", "config get", "step", "hss")
                or cmd.startswith(("config put ", "config save ", "step "))
                or (cmd.startswith("group ") and not cmd.endswith(" remove"))
            )
            if local and d["frames"]:
                raise RuntimeError("unexpected transmission")
            return d
        raise TimeoutError("no ACK — check lamp. No automatic retry")


def select_port(ports):
    # VID/PID identifies the USB bridge, not the board. state is the only probe.
    candidates = [
        p.device
        for p in ports
        if (p.vid, p.pid) == (0x303A, 0x1001)
        and (
            p.device.startswith(("/dev/cu.usbmodem", "/dev/ttyACM"))
            or re.fullmatch(r"COM[1-9][0-9]*", p.device, re.IGNORECASE)
        )
    ]
    if len(candidates) != 1:
        raise RuntimeError("Connect exactly one V24 USB controller")
    return candidates[0]


@contextlib.contextmanager
def app_lock():
    # Square Light shares this lock on macOS. Windows opens COM ports exclusively.
    if sys.platform != "darwin":
        yield
        return
    import fcntl

    APP_DATA.mkdir(mode=0o700, parents=True, exist_ok=True)
    fd = os.open(
        APP_DATA / "owner.lock", os.O_WRONLY | os.O_CREAT | os.O_NOFOLLOW, 0o600
    )
    with os.fdopen(fd, "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


@contextlib.contextmanager
def direct():
    import serial
    from serial.tools.list_ports import comports

    with app_lock():
        dev = serial.Serial(
            port=None, baudrate=115200, timeout=0.35, write_timeout=1, exclusive=True
        )
        dev.dtr = dev.rts = False
        dev.port = select_port(comports())
        with dev, io.StringIO() as log:
            dev.reset_input_buffer()
            yield Client(dev, log)


# HTTP first. Only fall back before sending a request. Never resend on timeout.
class PanelClient:
    def __init__(self, sock, token, log):
        self.sock = sock
        self.token = token
        self.log = log
        self.pair = None
        self.frames = []
        self.packets = []

    def call(self, cmd, expect=""):
        if not cmd.isascii() or any(ord(c) < 32 for c in cmd):
            raise ValueError("command format")
        params = {"cmd": cmd}
        if self.pair is not None:
            params.update(ch=self.pair[0], id=self.pair[1])
        conn = http.client.HTTPConnection("127.0.0.1", 18685, timeout=12)
        try:
            if self.sock is not None:
                conn.sock, self.sock = self.sock, None
            conn.request(
                "POST",
                "/v1/command",
                body=json.dumps(params),
                headers={
                    "Authorization": "Bearer " + self.token,
                    "Content-Type": "application/json",
                },
            )
            response = conn.getresponse()
            raw = response.read(8193).decode("utf8")
            if response.status != 200:
                raise RuntimeError(f"Square Light HTTP {response.status}: {raw[:245]}")
        finally:
            conn.close()
        d = decode_reply(raw)
        self.log.write(f"{time.time()} HTTP {cmd}\n{time.time()} @V24R {raw}\n")
        self.log.flush()
        if d["err"] != expect or bool(d["ok"]) == bool(expect):
            raise RuntimeError(d)
        self.packets = verify_tx(d, [])
        if self.packets.count("D5000009") != int(
            not expect and cmd.startswith("test ")
        ):
            raise RuntimeError("unexpected trigger count")
        if d.get("cfg"):
            self.pair = (d["cfg"]["ch"], d["cfg"]["id"])
        return d


@contextlib.contextmanager
def connect():
    if sys.platform != "darwin" or not TOKEN.exists():
        with direct() as c:
            yield c
        return
    try:
        sock = socket.create_connection(("127.0.0.1", 18685), timeout=12)
    except ConnectionRefusedError:
        with direct() as c:
            yield c
        return
    with sock:
        if TOKEN.stat().st_uid != os.getuid() or TOKEN.stat().st_mode & 0o077:
            raise PermissionError("Check Square Light token permissions")
        token = TOKEN.read_text().strip()
        with io.StringIO() as log:
            yield PanelClient(sock, token, log)


def main():
    p = argparse.ArgumentParser(description="Square Light · V24 controller")
    p.add_argument(
        "op",
        choices=[
            "state",
            "set",
            "test",
            "export",
            "import",
            "save",
            "hss",
            "step",
            "mode",
            "sync",
            "group",
            "solo",
        ],
    )
    p.add_argument("args", nargs="*")
    p.add_argument("--send", action="store_true", help="send radio command")
    p.add_argument("--apply", action="store_true", help="store config only")
    p.add_argument(
        "--channel",
        type=int,
        choices=range(1, 33),
        metavar="1..32",
        help="require this channel before sending",
    )
    p.add_argument(
        "--id",
        type=int,
        choices=range(100),
        metavar="0..99",
        help="require this ID before sending, zero means OFF",
    )
    a = p.parse_args()
    op = a.op
    args = a.args
    live = op in ("test", "set", "mode", "sync", "solo") or (op == "hss" and args)
    local = op in ("save", "import") or (op == "step" and args)
    if op == "group":
        if len(args) < 2 or args[0] not in tuple("ABCD"):
            p.error("group A/B/C/D add|remove|type|role")
        live = args[1:] == ["remove"]
        local = len(args) == 3 and (
            (args[1] in ("type", "add") and args[2] in ("X", "S", "L"))
            or (args[1] == "role" and args[2] in ("0", "1", "2", "3", "4"))
        )
        if not (local or live):
            p.error("group syntax")
    if op == "import" and a.send:
        live = True
    if live and not a.send:
        p.error("--send required")
    if live and (a.channel is None or a.id is None):
        p.error("specify the current --channel and --id before a radio command")
    if local and not a.apply:
        p.error("--apply required")
    if op in ("test", "export", "import", "save") and len(args) != 1:
        p.error("one argument required")
    if op in ("state", "sync") and args:
        p.error("no args")
    if op == "solo" and (len(args) != 1 or args[0] not in ("A", "B", "C", "D", "off")):
        p.error("solo A/B/C/D/off")
    if op == "save" and args[0] not in ("1", "2", "3", "4"):
        p.error("slot 1 to 4")
    if op == "mode" and (len(args) != 2 or args[1] not in ("M", "OFF")):
        p.error("mode A M or mode B OFF")
    if op == "hss" and args not in ([], ["on"], ["off"]):
        p.error("hss on/off")
    if op == "step" and args not in ([], ["1.0"], ["0.3"], ["0.1"]):
        p.error("step 1.0/0.3/0.1")
    if op == "set" and not args:
        p.error("set A X 1/64, set B S +, set preset 1, set link +, set both")
    cmd = " ".join([op] + args)
    if op == "import":
        cmd = ("config replace " if a.send else "config put ") + compact(
            json.loads(
                Path(args[0]).read_text(encoding="utf-8-sig"), object_pairs_hook=unique
            )
        )
    if op == "export":
        cmd = "config get"
    if op == "save":
        cmd = "config save " + args[0]
    if op == "export" and Path(args[0]).exists():
        p.error("output file exists")
    with connect() as c:
        status = c.call("state")
        if status.get("cfg", {}).get("v") != 24 or status.get("frames") != 0:
            p.error("expected a read-only V24 controller response")
        if live and (status["cfg"]["ch"], status["cfg"]["id"]) != (a.channel, a.id):
            p.error("channel or ID changed, check state and specify --channel / --id")
        r = c.call(cmd) if op != "state" else status
    if op == "export":
        fd = os.open(args[0], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as out:
            json.dump(r["cfg"], out, indent=2)
    r["requested"] = describe(dict(r["cfg"], live=r["output"]))
    print(json.dumps(r, ensure_ascii=False))


if __name__ == "__main__":
    try:
        main()
    except (
        OSError,
        RuntimeError,
        ValueError,
        http.client.HTTPException,
        ImportError,
    ) as err:
        sys.exit(f"Square Light: {err}")
