"""Verify the exact Markdown examples against firmware and client bytes. No BLE."""
# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from ble import SERVICE, RX, TX, encode, tag, verify

doc = Path('../../docs/ble-protocol.md').read_text()
for uuid in (SERVICE, RX, TX):
    assert uuid.upper() in doc
rx, tx = [line.encode() + b'\n' for line in re.findall(r'^(\{.*\})$', doc, re.M)]
raw = next(l for l in Path(sys.argv[1]).read_bytes().splitlines() if l.startswith(b'{"v"'))
dummy = bytes(32)
assert tx == raw[:-1] + b',"sig":"' + tag(dummy, raw).encode() + b'"}\n'
s = verify(dummy, tx)
assert encode(dummy, s, 1, 'set A - 1/32')[0] == rx
for mtu in range(23, 201):
    for line in (rx, tx):
        pieces = [line[i:i+mtu-3] for i in range(0, len(line), mtu-3)]
        assert b''.join(pieces) == line and pieces[-1].endswith(b'\n')
        assert all(b'\n' not in p for p in pieces[:-1])
for sample in (tx[:-1], tx.replace(b'"ch":11', b'"ch":12'), tx[1:]):
    try:
        verify(dummy, sample)
    except ValueError:
        continue
    raise AssertionError('incomplete or changed snapshot accepted')
print('PASS: C / Markdown / Python, RX and TX bytes, MTU 23 through 200.')
