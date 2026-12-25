#!/usr/bin/env python3
"""SquareV1 Mac BLE check. Defaults to authenticated read only. Never retry a write."""
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import asyncio
import hmac
import json
import os
from pathlib import Path
import re
import stat
import time

SERVICE = '53512401-9a84-45f8-ba1d-535111072a10'
RX, TX = SERVICE[:-2] + '11', SERVICE[:-2] + '12'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def key_file(path):
    p = Path(path)
    require(p.is_file() and not p.is_symlink() and p.stat().st_uid == os.getuid()
            and stat.S_IMODE(p.stat().st_mode) == 0o600, '需要当前用户的 0600 本地密钥文件')
    key = p.read_bytes()
    require(len(key) == 32, '需要 32 字节密钥')
    return key


def tag(key, data):
    return hmac.digest(key, data, 'sha256')[:16].hex()


def verify(key, raw):
    raw = bytes(raw)
    body, sep, trailer = raw.rpartition(b',"sig":"')
    require(sep and len(raw) <= 512 and len(trailer) == 35 and trailer.endswith(b'"}\n')
            and hmac.compare_digest(tag(key, body + b'}').encode(), trailer[:32]), '快照不完整或签名不符')
    state = json.loads(raw)
    require(state['v'] == 1, '需要 V1 固件')
    return state


def encode(key, s, n, cmd):
    require(re.fullmatch(r'[A-Za-z0-9 ./+*-]{1,42}', cmd), '指令格式错误')
    mac = tag(key, f"RX1|{s['nonce']}|{n}|{s['ch']}|{s['id']}|{cmd}".encode())
    return (json.dumps(dict(n=n, cmd=cmd, mac=mac), separators=(',', ':')) + '\n').encode(), mac[:16]


def show(s):
    # Local operational values only. Omit session credentials and identifiers.
    print(json.dumps({k: v for k, v in s.items() if k not in ('nonce', 'sig', 'ack')},
                     separators=(',', ':')), flush=True)


async def probe(args):
    from bleak import BleakClient, BleakScanner
    key = key_file(args.key)
    cmds = args.cmd
    if cmds:
        require(args.ch is not None and args.id is not None, '写入需指定 --ch 及 --id')
        require(all(not c.startswith('test') for c in cmds), '此验收工具禁用试闪')
    if len(cmds) > 1:
        require(2 <= len(cmds) <= 8 and all(re.fullmatch(r'set [A-D] - (?:[+-]|1/[0-9]+(?:\.[0-9]+|\+0\.[0-9])?)', c)
                and c[4] == cmds[0][4] for c in cmds), '连写仅允许同组 2–8 次调功')
    device = await BleakScanner.find_device_by_filter(
        lambda d, a: SERVICE in a.service_uuids, service_uuids=[SERVICE], timeout=8)
    require(device is not None, '未找到 SquareV1，请检查供电和占用情况')
    queue = asyncio.Queue()
    partial = bytearray()

    def notify(_, data):
        if data.startswith(b'{"v":1,'):
            partial.clear()
        partial.extend(data)
        if partial.endswith(b'\n'):
            queue.put_nowait(bytes(partial))
            partial.clear()
        elif len(partial) > 512:
            partial.clear()

    def disconnected(_):
        queue.put_nowait(None)

    async with BleakClient(device, disconnected_callback=disconnected, timeout=8) as client:
        s = verify(key, await client.read_gatt_char(TX))
        if not cmds:
            show(s)
            return
        require((s['ch'], s['id']) == (args.ch, args.id), '地址不匹配，未写入')
        require(s['status'] not in ('preview', 'rf'), '板端忙')
        await client.start_notify(TX, notify)
        first = await asyncio.wait_for(queue.get(), 3)
        require(first and verify(key, first) == s, '订阅快照不一致，未写入')
        batch = [encode(key, s, s['n'] + i + 1, cmd) for i, cmd in enumerate(cmds)]
        ack = batch[-1][1]
        mtu = min(client.services.get_characteristic(RX).max_write_without_response_size, 197)
        start = time.monotonic()
        for line, _ in batch:
            for i in range(0, len(line), mtu):
                await client.write_gatt_char(RX, line[i:i + mtu],
                                             response=not (args.wwr or len(cmds) > 1))
        while True:
            raw = await asyncio.wait_for(queue.get(), 5)
            if raw is None:
                break
            result = verify(key, raw)
            print('TX', result['status'], result['n'], result['err'], flush=True)
            if result['ack'] == ack and result['status'] in ('ok', 'error'):
                break
    if raw is None:
        # Radio work briefly stops BLE. Reconnect only for a signed READ.
        await asyncio.sleep(0.35)
        async with BleakClient(device, timeout=9) as client:
            result = verify(key, await client.read_gatt_char(TX))
    print(f"{time.monotonic() - start:.2f}s", flush=True)
    show(result)
    require(result['ack'] == ack, '没有本次最终回执，先查灯屏')
    require(result['status'] == 'ok', '板端未确认成功')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--key', default=os.environ.get('SQUARE_KEY_PATH', ''))
    parser.add_argument('--ch', type=int)
    parser.add_argument('--id', type=int)
    parser.add_argument('--wwr', action='store_true', help='Write Without Response')
    parser.add_argument('cmd', nargs='*', help='one quoted command, or one group power burst')
    try:
        asyncio.run(asyncio.wait_for(probe(parser.parse_args()), 30))
    except Exception as e:
        reason = str(e) if isinstance(e, ValueError) else type(e).__name__
        raise SystemExit(f'{reason}。未自动重发。请先只读核对状态和灯屏。')
