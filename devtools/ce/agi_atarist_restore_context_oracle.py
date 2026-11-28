#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe original successful-restore exclusive reset and saved global ID.

The complete disk/resource path is qualified separately by the supplied actual
original lifecycle report. This probe executes its final reset instruction.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from audit_agi_atarist import IDENTITY


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'lifecycle', 'save-disk', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    assert not args.output.exists()
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    lifecycle = json.loads(args.lifecycle.read_text())
    disk = args.save_disk.read_bytes()
    assert lifecycle['result'] == 'PASS' and lifecycle['original_interpreter_sha256'] == IDENTITY
    assert hashlib.sha256(disk).hexdigest() == lifecycle['save_disk_sha256']
    assert disk[:3] == bytes.fromhex('123403') and int.from_bytes(disk[3:5], 'little') == 1876
    global_id = disk[5 + 0x8bb8 - 0x8466]
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    cpu = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    cpu.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0, prg[28:28+text+data])
    results = []
    for active, index in ((0,0), (0,1), (1,0), (1,1)):
        cpu.mem_write(0x9120, bytes([active]))
        cpu.mem_write(0x9144, bytes([index]))
        cpu.reg_write(UC_M68K_REG_SR, 0x2000)
        cpu.emu_start(0x52ec, 0x52f2, count=2)
        assert cpu.reg_read(UC_M68K_REG_PC) == 0x52f2
        after = cpu.mem_read(0x9120, 1)[0]
        assert after == 0 and cpu.mem_read(0x9144, 1)[0] == index
        results.append(dict(before_active=active, index=index, after_active=after))
    report = dict(result='PASS', original_interpreter_sha256=IDENTITY, results=results,
                  saved_global_logic=global_id, stubbed_helpers=[],
                  lifecycle_sha256=hashlib.sha256(args.lifecycle.read_bytes()).hexdigest(),
                  limitations=['Final successful-restore reset instruction only; complete path evidence is the supplied actual disk lifecycle',
                               'Global ID read from actual original1876-byte serialized global block; no original save payload published'])
    args.output.write_text(json.dumps(report, indent=2)+'\n')
    print('PASS', results, 'saved global', global_id)


if __name__ == '__main__':
    main()
