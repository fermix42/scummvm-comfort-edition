#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original opcode 44 and numeric editing/conversion with queued keys.

Original keyboard-read and display helpers are stubbed, not the editor or number
converter. Results are bounded contracts, not a full-system keyboard/UI test.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY


def capture(prg, sequences):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    queue, echoes = [], []

    def helper(cpu, address, size, unused):
        if address not in (0x4a6e, 0x6c08, 0x6c2a, 0x6c4c, 0x570a, 0x2738):
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        if address == 0x2738:
            assert queue, 'Original requested more keys than supplied'
            cpu.reg_write(UC_M68K_REG_D0, queue.pop(0))
        elif address == 0x570a:
            echoes.append(int.from_bytes(cpu.mem_read(sp + 4, 2), 'big'))
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, helper)
    results = []
    for keys in sequences:
        queue, echoes = list(keys), []
        u.mem_write(0x28000, bytes([0x44, 1, 20, 0]))
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x28000))
        u.emu_start(0x4c, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00 and not queue
        results.append({'keys': keys, 'value': u.mem_read(0x8485 + 20, 1)[0], 'echoed': echoes})
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    assert not args.output.exists()
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    inputs = ['', '0', '1', '12', '123', '1234', '255', '256', '999', '-1', '+1', ' 1', '1a2', 'abc']
    cases = []
    for text in inputs:
        keys = [ord(c) for c in text] + [13]
        cases.extend(capture(prg, [keys]))
    cases.extend(capture(prg, [[49, 50, 8, 51, 13]]))
    cancellation = capture(prg, [[49, 50, 13], [27]])
    result = {'original_interpreter_sha256': IDENTITY, 'cases': cases,
              'sequential_cancel': cancellation,
              'established': 'Input capacity 4 includes terminator: at most 3 characters; ASCII-space skip and digit prefix, low byte stored',
              'limitations': ['Keyboard-read/display/caret helpers stubbed',
                              'Escape does not initialize/copy caller scratch; observed repeat depends on reused stack, not a specified safe cancellation value']}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({'cases': len(cases), '1234_value': cases[5]['value'], 'cancel_sequence': cancellation}))


if __name__ == '__main__':
    main()
