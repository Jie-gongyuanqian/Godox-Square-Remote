"""Program the USB-only build with ESP-IDF's esptool 5. Never select a port by order."""
import argparse
import hashlib
import json
import os
from pathlib import Path

import esptool
from serial.tools.list_ports import comports


def check(ok, why):
    if not ok:
        raise SystemExit(why)


def program():
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', required=True)
    parser.add_argument('--mac', required=True, help='Expected native USB serial / base MAC')
    parser.add_argument('--backup', required=True, type=Path, help='New file for the old 4 MiB image')
    args = parser.parse_args()
    mac = bytes.fromhex(args.mac.replace(':', ''))
    check(len(mac) == 6, 'Invalid MAC')
    build = Path(__file__).resolve().parent / 'build'
    spec = json.loads((build / 'flasher_args.json').read_text())
    check(spec['extra_esptool_args']['chip'] == 'esp32s3'
          and spec['flash_settings']['flash_size'] == '4MB'
          and spec['flash_files'] == {'0x0': 'bootloader/bootloader.bin',
                                      '0x8000': 'partition_table/partition-table.bin',
                                      '0x10000': 'square_usb.bin'}, 'Wrong build target')
    images = [(int(offset, 0), (build / name).read_bytes())
              for offset, name in spec['flash_files'].items()]
    check(all(0 < len(buf) <= {0: 0x8000, 0x8000: 0x1000, 0x10000: 0x3f0000}[addr]
              for addr, buf in images), 'Invalid image size')
    ports = [p for p in comports() if p.device == args.port
             and (p.vid, p.pid) == (0x303a, 0x1001)
             and (p.serial_number or '').replace(':', '').lower() == mac.hex()]
    check(len(ports) == 1, 'Wrong USB port or board identity')
    check(not args.backup.exists() and args.backup.parent.is_dir(), 'Choose an unused backup path')
    with esptool.detect_chip(args.port, connect_mode='usb-reset', connect_attempts=1) as rom:
        check(rom.CHIP_NAME == 'ESP32-S3' and bytes(rom.read_mac()) == mac, 'Wrong chip or MAC')
        print(rom.get_chip_description(), mac.hex(':'))
        esp = esptool.run_stub(rom)
        esptool.attach_flash(esp)
        size = esptool.detect_flash_size(esp)
        check(size == '4MB', f'Expected 4MB, detected {size}')
        esp.change_baud(460800)
        old = esptool.read_flash(esp, 0, 0x400000, flash_size='4MB', no_progress=True)
        check(len(old) == 0x400000, 'Short backup')
        with args.backup.open('xb') as f:
            if hasattr(os, "fchmod"):
                os.fchmod(f.fileno(), 0o600)
            f.write(old)
            f.flush()
            os.fsync(f.fileno())
        check(args.backup.read_bytes() == old, 'Backup verification failed')
        print('Backup SHA256', hashlib.sha256(old).hexdigest())
        # Never issue an erase-all, or write the NVS or PHY partitions.
        esptool.write_flash(esp, images, **spec['flash_settings'], no_progress=True)
        esptool.verify_flash(esp, images, **spec['flash_settings'])
        esptool.reset_chip(esp, 'hard-reset')


if __name__ == '__main__':
    program()
