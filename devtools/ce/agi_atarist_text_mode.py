#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original physical text/graphics transitions with a BIOS boundary."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_A5, UC_M68K_REG_A6, UC_M68K_REG_PC)
    text, data = struct.unpack_from('>II', prg, 2)
    results = []
    for mode in ('text', 'graphics', 'clear'):
        for hardware in (0, 1):
            u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
            u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
            u.mem_map(0, 0x100000)
            u.mem_write(0, prg[28:28+text+data])
            u.mem_write(0x842a, struct.pack('>I', 0x40000))
            u.mem_write(0x902c, struct.pack('>I', 0x50000))
            u.mem_write(0x7b92, bytes([hardware]))
            u.mem_write(0x7b3e, bytes([6, 7]))
            initial = bytes((n*37+11)&255 for n in range(32000))
            logical = bytes((n*13+7)&255 for n in range(26880))
            u.mem_write(0x40000, initial)
            u.mem_write(0x50000, logical)
            u.mem_write(0x20000, bytes([14]))
            calls = []
            def hook(cpu, pc, size, unused):
                if pc != 0x3e96:
                    return
                sp = cpu.reg_read(UC_M68K_REG_A7)
                calls.append(bytes(cpu.mem_read(sp+4, 16)).hex())
                cpu.reg_write(UC_M68K_REG_A7, sp+4)
                cpu.reg_write(UC_M68K_REG_PC, int.from_bytes(cpu.mem_read(sp, 4), 'big'))
            u.hook_add(UC_HOOK_CODE, hook)
            u.reg_write(UC_M68K_REG_SR, 0x2000)
            u.reg_write(UC_M68K_REG_A7, 0x90000)
            u.reg_write(UC_M68K_REG_A6, 0x91000)
            u.reg_write(UC_M68K_REG_A5, 0x20000)
            u.emu_start(dict(text=0xffa, graphics=0x1010, clear=0x102e)[mode], 0x1098, count=200000)
            assert u.reg_read(UC_M68K_REG_PC) == 0x1098
            actual = bytes(u.mem_read(0x40000, 32000))
            expected = dict(text=bytes(32000), graphics=logical+bytes(5120), clear=initial[:26880]+bytes(5120))[mode]
            assert actual == expected, (mode, hardware)
            assert bytes(u.mem_read(0x50000, 26880)) == logical
            results.append(dict(mode=mode, hardware=hardware, physical_sha256=hashlib.sha256(actual).hexdigest(),
                logical_preserved=True, cursor=list(u.mem_read(0x7b3e, 2)), color=int.from_bytes(u.mem_read(0x8bbe, 1), 'big')&15,
                prompt_redraw=int.from_bytes(u.mem_read(0x92a4, 1), 'big'), bios_calls=calls))
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--artifacts', type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    if a.reuse_original:
        cached = json.loads(a.reuse_original.read_text())
        assert cached['original_interpreter_sha256'] == IDENTITY
        rows = cached['results']
    else:
        rows = capture(prg)
    report = dict(result='PASS', original_interpreter_sha256=IDENTITY, results=rows,
        limitations=['Original command branches and185a/1bc0/1bb8/1ba0/5882/cursor/color helpers execute',
                     'Only3e96 TOS BIOS supplied;fixed framebuffer pointer avoids BIOS allocation;no TOS font/raster claim;compiled comparison separate'])
    (a.artifacts/'original.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS original transitions', len(rows))
    if not a.exe:
        return
    from test_cli_client import Client
    from test_kq2_atarist import enter_game
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    comparisons = []
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for mode, name in enumerate(('text', 'graphics', 'clear')):
            original = next(row for row in rows if row['mode'] == name and row['hardware'] == 0)
            got = c.command('agi_fixtures', cases=[dict(kind='text_mode', resource=mode)])['results'][0]
            expected_colors = [0]*25 if mode == 0 else [3]*21+[0]*4 if mode == 1 else [5]*21+[0]*4
            expected_rows = [[got['row_pixels'] if n == color else 0 for n in range(16)] for color in expected_colors]
            want = dict(rows=expected_rows, cursor_row=original['cursor'][0], cursor_column=original['cursor'][1],
                        color=original['color'], visual='690003', priority='690004')
            # Text entry sets14; graphics/clear retain initialized15. Logical
            # planes remain unchanged; row histograms avoid hardware encoding.
            differences = [field for field in want if got[field] != want[field]]
            comparisons.append(dict(mode=name, original=want, ce=got, differences=differences))
        c.close()
    except BaseException:
        c.abort()
        raise
    failed = [row for row in comparisons if row['differences']]
    summary = dict(result='MISMATCH' if failed else 'PASS', cases=3, mismatches=len(failed),
        exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(), comparisons=comparisons,
        limitations=report['limitations']+['Native fixed flat logical planes and display5;compare normalized row color counts,not hardware framebuffer byte encoding',
            'Detached TextMgr disables prompt/status;outer command transition,not subsequent prompt service or arbitrary text raster'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary, indent=2)+'\n')
    print(summary['result'], [(row['mode'], row['differences']) for row in comparisons])
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
