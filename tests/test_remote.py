"""Offline CLI tests. No socket, USB session, or radio needed."""

import contextlib
import io
import json
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch, Mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import remote


class USB(unittest.TestCase):
    def setUp(self):
        self.cfg = json.loads((ROOT / "factory-v24.json").read_text())

    def test_choose_only_one(self):
        board = SimpleNamespace(device="/dev/cu.usbmodemTEST", vid=0x303A, pid=0x1001)
        other = SimpleNamespace(device="/dev/cu.usbmodemFAKE", vid=None, pid=None)
        self.assertEqual(remote.select_port([other, board]), board.device)
        for ports in ([], [other], [board, board]):
            with self.assertRaises(RuntimeError):
                remote.select_port(ports)

    def test_windows_com(self):
        usb = SimpleNamespace(vid=0x303A, pid=0x1001, device="COM13")
        self.assertEqual(remote.select_port([usb]), "COM13")
        with (
            patch.object(remote.sys, "platform", "win32"),
            patch.object(
                remote, "direct", return_value=contextlib.nullcontext("COM13")
            ),
            patch.object(remote.socket, "create_connection") as http,
        ):
            with remote.connect() as client:
                self.assertEqual(client, "COM13")
            http.assert_not_called()
            with remote.app_lock():
                pass
        usb.device = "COM0"
        with self.assertRaises(RuntimeError):
            remote.select_port([usb])

    def test_direct_v24_crc(self):
        device = Mock()

        def write(line):
            header, crc = line.decode().strip().split(" *")
            self.assertEqual(remote.checksum(header), crc)
            prefix, seq, cmd = header.split()
            self.assertEqual((prefix, cmd), ("@V24", "state"))
            result = json.dumps(
                dict(seq=int(seq), ok=1, err="", frames=0, tx="", cfg=self.cfg),
                separators=(",", ":"),
            )
            data = result[:-1] + ',"crc":"' + remote.checksum(result) + '"}'
            device.readline.return_value = ("@V24R " + data + "\n").encode()

        device.write.side_effect = write
        d = remote.Client(device, io.StringIO()).call("state")
        self.assertEqual(d["cfg"], self.cfg)
        self.assertEqual(
            remote.compact(self.cfg), (ROOT / "factory-v24.json").read_text().strip()
        )
        with self.assertRaises(ValueError):
            remote.decode_reply(
                device.readline.return_value.decode()
                .split(" ", 1)[1]
                .replace('"ok":1', '"ok":0')
                .strip()
            )

    def test_no_fallback_after_timeout(self):
        with (
            patch.object(remote.sys, "platform", "darwin"),
            patch.object(remote, "TOKEN") as token,
            patch.object(remote.socket, "create_connection", side_effect=TimeoutError),
            patch.object(remote, "direct") as direct,
        ):
            token.exists.return_value = True
            with self.assertRaises(TimeoutError):
                with remote.connect():
                    self.fail()
            direct.assert_not_called()

    def test_send_address_guard(self):
        for args, writes in [
            (["sync"], 0),
            (["sync", "--send"], 0),
            (["sync", "--send", "--channel", "2", "--id", "0"], 1),
        ]:
            client = Mock()
            client.call.return_value = {"cfg": self.cfg, "frames": 0}
            with (
                patch.object(
                    remote, "connect", return_value=contextlib.nullcontext(client)
                ),
                patch.object(sys, "argv", ["remote.py"] + args),
                contextlib.redirect_stderr(io.StringIO()),
            ):
                with self.assertRaises(SystemExit):
                    remote.main()
                self.assertEqual(client.call.call_count, writes)
                if writes:
                    client.call.assert_called_once_with("state")


if __name__ == "__main__":
    unittest.main()
