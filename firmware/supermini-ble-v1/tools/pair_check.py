#!/usr/bin/env python3
"""SquareV1 physical pairing check. No light commands. No key file by default."""
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import asyncio
import os
import sys
import time
from pathlib import Path
from bleak import BleakClient, BleakScanner
from ble import SERVICE, TX, verify, tag, require

PAIR = SERVICE[:-2] + '13'


async def discover(name, timeout):
    d = await BleakScanner.find_device_by_filter(
        lambda d, a: SERVICE in a.service_uuids and a.local_name == name,
        service_uuids=[SERVICE], timeout=timeout)
    require(d is not None, '未发现 ' + name)
    return d


async def denied(client):
    require(client.services.get_characteristic(PAIR) is not None, '找不到 Pair 特征')
    try:
        data = await client.read_gatt_char(PAIR)
    except Exception as e:
        # Do not mistake a transport error or absent device for a permissions check.
        text = str(e).lower()
        if client.is_connected and any(x in text for x in ('authorization', 'code=8', '0x08', '授权')):
            print('PASS Pair outside window denied (ATT 0x08)', flush=True)
            return
        raise
    require(not data, '配对窗口外意外返回数据')
    print('PASS Pair outside window empty', flush=True)


async def main(args):
    if args.mode == 'closed':
        async with BleakClient(await discover('SquareV1', 9)) as c:
            await denied(c)
        return
    print('Waiting for SquareP1', flush=True)
    device = await discover('SquareP1', args.wait)
    start = time.monotonic()
    print('PASS pairing advertisement', flush=True)
    if args.mode == 'expire':
        normal = await discover('SquareV1', 37)
        require(normal.address == device.address, '设备不符')
        print('Normal advertisement after %.2fs' % (time.monotonic()-start), flush=True)
        async with BleakClient(normal) as c:
            await denied(c)
        return
    async with BleakClient(device, timeout=9) as c:
        from cryptography.hazmat.primitives import hashes, serialization
        from cryptography.hazmat.primitives.asymmetric import ec
        from cryptography.hazmat.primitives.kdf.hkdf import HKDF
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM
        client_key = ec.generate_private_key(ec.SECP256R1())
        pub = client_key.public_key().public_bytes(
            serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)
        await c.write_gatt_char(PAIR, pub, response=True)
        sealed = bytes(await c.read_gatt_char(PAIR))
        require(len(sealed) == 125, '无有效配对包')
        peer = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), sealed[:65])
        info = b'SquareV1/Pair/1'
        wrapper = HKDF(algorithm=hashes.SHA256(), length=32, salt=sealed[:65], info=info).derive(
            client_key.exchange(ec.ECDH(), peer))
        key = AESGCM(wrapper).decrypt(sealed[65:77], sealed[77:], info)
        require(len(key) == 32, '密钥长度错误')
        snapshot = verify(key, await c.read_gatt_char(TX))
        print('PASS key length + TX signature', flush=True)
        proof = bytes.fromhex(tag(key, ('PAIR1|' + snapshot['nonce']).encode()))
        await c.write_gatt_char(PAIR, proof, response=True)
        print('PASS pair confirmation', flush=True)
        await denied(c)
        if args.save:
            fd = os.open(Path(args.save), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, 'wb') as out:
                out.write(key)
    normal = await discover('SquareV1', 9)
    require(normal.address == device.address, '设备不符')
    async with BleakClient(normal) as c:
        state = verify(key, await c.read_gatt_char(TX))
        require(snapshot['nonce'] != state['nonce'], '未刷新会话')
        await denied(c)
        print('PASS normal reconnect + fresh signed state', flush=True)


if __name__ == '__main__':
    args = argparse.ArgumentParser()
    args.add_argument('mode', choices=['closed', 'claim', 'expire'])
    args.add_argument('--wait', type=int, default=60)
    args.add_argument('--save', help='Optional NEW local private key file for Mac-only checks')
    opts = args.parse_args()
    try:
        asyncio.run(asyncio.wait_for(main(opts), opts.wait + 50))
    except Exception as error:
        print(str(error) if isinstance(error, ValueError) else type(error).__name__, file=sys.stderr)
        sys.exit(1)
