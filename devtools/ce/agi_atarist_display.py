#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original positioned display caller over the actual title message resources."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from agi_atarist_logic_text_differential import messages


def capture(prg, game, sites):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_A5, UC_M68K_REG_A6, UC_M68K_REG_PC)
    text, data = struct.unpack_from('>II', prg, 2)
    corpus = messages(game)
    results = []
    for site in sites:
        texts = corpus[site['logic']]
        table = bytearray(2*(len(texts)+1))
        for n, value in enumerate(texts, 1):
            struct.pack_into('<H', table, n*2, len(table))
            table.extend(value.encode('latin1')+b'\0')
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x100000)
        u.mem_write(0, prg[28:28+text+data])
        u.mem_write(0x40000, bytes(table))
        u.mem_write(0x35004, struct.pack('>I', 0x40000))
        u.mem_write(0x35009, bytes([len(texts)]))
        u.mem_write(0x90c6, struct.pack('>I', 0x35000))
        u.mem_write(0x7b3e, bytes([6, 7]))
        u.mem_write(0x8bbe, bytes([0xf3]))
        u.mem_write(0x20000, bytes(site['operands']))
        output = bytearray()
        def hook(cpu, pc, size, unused):
            if pc not in (0x3e96, 0x570a): return
            sp = cpu.reg_read(UC_M68K_REG_A7)
            if pc == 0x570a:
                output.append(int.from_bytes(cpu.mem_read(sp+4, 2), 'big')&255)
            cpu.reg_write(UC_M68K_REG_A7, sp+4)
            cpu.reg_write(UC_M68K_REG_PC, int.from_bytes(cpu.mem_read(sp, 4), 'big'))
        u.hook_add(UC_HOOK_CODE, hook)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x90000)
        u.reg_write(UC_M68K_REG_A6, 0x91000)
        u.reg_write(UC_M68K_REG_A5, 0x20000)
        u.emu_start(0xf4c, 0x1098, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x1098
        results.append(dict(site=site, stream_hex=output.hex(), cursor=list(u.mem_read(0x7b3e, 2)),
            color=int.from_bytes(u.mem_read(0x8bbe, 1), 'big')&15,
            paging=int.from_bytes(u.mem_read(0x7b41, 1), 'big')))
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'game', 'audit', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    audit = json.loads(a.audit.read_text())
    sites = [row for row in audit['sites']['commands'] if row['opcode']==80]
    assert len(sites)==20 and all(row['logic']==97 for row in sites)
    rows = capture(prg, a.game, sites)
    a.artifacts.mkdir(parents=True, exist_ok=False)
    result = dict(result='PASS original capture', original_interpreter_sha256=IDENTITY,
        rows=rows, limitations=['Actualf4c command,4bca lookup,4c52 printf,cursor/color helpers;decoded tables supplied from actual resources',
            '570a character sink and3e96 BIOS boundary;not raster,hard wrapping or native equivalence',
            'Original positioned display calls4c52 printf,not4aaa source-aware word wrapper;do not generalize ordinary print formatting'])
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    assert all(row['cursor']==[6,7] and row['color']==3 and row['paging']==1 for row in rows)
    print('Original display sites',len(rows),'cursor/color preserved')


if __name__ == '__main__':
    main()
