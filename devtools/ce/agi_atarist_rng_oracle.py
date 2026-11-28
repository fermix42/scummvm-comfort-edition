#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute the exact original ST RNG and its bounded consumers on M68000.

Startup's XBIOS seed request is stubbed with controlled values, not emulated.
No CE implementation/formula supplies expected output. Keep original PRG private.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_D0, UC_M68K_REG_PC
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    assert struct.unpack_from('>I', prg, 28 + 0x7cf6 + 14 * 4)[0] == 0x3eb4
    assert prg[28 + 0x3eb4:28 + 0x3eb6] == b'\x4e\x4e'  # trap #14
    host_seed, draws, seed_calls = 0, 0, []

    def seed_stub(cpu, address, size, unused):
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret, selector, function = struct.unpack('>IHH', bytes(cpu.mem_read(sp, 8)))
        assert selector == 14 and function == 17
        seed_calls.append({'selector': selector, 'function': function, 'returned': host_seed})
        cpu.reg_write(UC_M68K_REG_D0, host_seed)
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)

    def count_draw(cpu, address, size, unused):
        nonlocal draws
        draws += 1

    u.hook_add(UC_HOOK_CODE, seed_stub, begin=0x3e96, end=0x3e96)
    u.hook_add(UC_HOOK_CODE, count_draw, begin=0x4daa, end=0x4daa)

    def call(address, args=b''):
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00) + args)
        u.emu_start(address, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        return u.reg_read(UC_M68K_REG_D0)

    def seed():
        return int.from_bytes(u.mem_read(0x9048, 2), 'big')

    results = []
    for value in (0, 1, 2, 7, 0x1234, 0x7fff, 0x8000, 0xffff):
        host_seed = value
        draws = 0
        call(0x4d88)
        startup = {'host_seed': value, 'seed_after_startup': seed(), 'draws': draws}
        assert draws == 2
        for mode in ('raw', 'script_random', 'direction'):
            u.mem_write(0x9048, struct.pack('>H', value))
            stream = []
            for index in range(512):
                draws = 0
                if mode == 'script_random':
                    u.mem_write(0x28000, bytes([0x13, 20, 0]))
                    call(0x4c, struct.pack('>I', 0x28000))
                    output = u.mem_read(0x8485 + 20, 1)[0]
                else:
                    output = call(0x4daa if mode == 'raw' else 0x700c) & 255
                stream.append({'value': output, 'seed': seed(), 'draws': draws})
            results.append({'mode': mode, 'initial_seed': value, 'startup': startup, 'stream': stream})
        for old_count in (0, 1, 6, 7, 8, 127, 128, 129, 255):
            for stationary in (False, True):
                u.mem_write(0x9048, struct.pack('>H', value))
                obj = bytearray(66)
                struct.pack_into('>HH', obj, 4, 100, 100)
                struct.pack_into('>HH', obj, 0x26, 100 if stationary else 99, 100)
                struct.pack_into('>H', obj, 0x34, 3)
                obj[0x3e] = old_count
                u.mem_write(0x26000, bytes(obj))
                draws = 0
                call(0x6fa6, struct.pack('>I', 0x26000))
                results.append({'mode': 'wander', 'initial_seed': value,
                                'old_count': old_count, 'stationary': stationary,
                                'direction': int.from_bytes(u.mem_read(0x26034, 2), 'big'),
                                'count': u.mem_read(0x2603e, 1)[0], 'seed': seed(), 'draws': draws})
        for old_count in (0, 1, 127, 128, 255):
            for step in (1, 2, 8):
                for stationary in (False, True):
                    for x, y in ((90, 100), (110, 100), (100, 100), (0, 167), (159, 0)):
                        u.mem_write(0x9048, struct.pack('>H', value))
                        u.mem_write(0x919a, struct.pack('>I', 0x26000))
                        ego, obj = bytearray(66), bytearray(66)
                        struct.pack_into('>HH', ego, 4, 100, 100)
                        struct.pack_into('>H', ego, 0x2a, 6)
                        struct.pack_into('>HH', obj, 4, x, y)
                        struct.pack_into('>hh', obj, 0x26, x if stationary else x - 1, y)
                        struct.pack_into('>H', obj, 0x2a, 10)
                        struct.pack_into('>H', obj, 0x2e, step)
                        struct.pack_into('>HH', obj, 0x34, 3, 2)
                        obj[0x3e:0x41] = bytes([2, 22, old_count])
                        u.mem_write(0x26000, bytes(ego) + bytes(obj))
                        u.mem_write(0x8485 + 22, b'\0')
                        draws = 0
                        call(0x2992, struct.pack('>I', 0x26042))
                        results.append({'mode': 'follow', 'initial_seed': value,
                                        'old_count': old_count, 'stationary': stationary,
                                        'step': step, 'x': x, 'y': y,
                                        'direction': int.from_bytes(u.mem_read(0x26042 + 0x34, 2), 'big'),
                                        'motion': int.from_bytes(u.mem_read(0x26042 + 0x36, 2), 'big'),
                                        'count': u.mem_read(0x26042 + 0x40, 1)[0],
                                        'completion': u.mem_read(0x8485 + 22, 1)[0],
                                        'seed': seed(), 'draws': draws})
        restart_stubs = (0x6770, 0x6c2a, 0x254e, 0x2798, 0x3d3a,
                         0x599a, 0x2fde, 0x2bb0, 0x6c6c)

        def restart_helper(cpu, address, size, unused):
            if address in restart_stubs:
                sp = cpu.reg_read(UC_M68K_REG_A7)
                ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
                if address == 0x2798:
                    cpu.reg_write(UC_M68K_REG_D0, 1)  # Confirm restart.
                cpu.reg_write(UC_M68K_REG_A7, sp + 4)
                cpu.reg_write(UC_M68K_REG_PC, ret)
        hook = u.hook_add(UC_HOOK_CODE, restart_helper)
        try:
            u.mem_write(0x9048, struct.pack('>H', value))
            u.mem_write(0x919a, struct.pack('>I', 0x26000))
            u.mem_write(0x900a, b'\0\0')
            draws = 0
            result = call(0x4dce)
            assert result == 1 and seed() == value and draws == 0
            results.append({'mode': 'restart', 'initial_seed': value,
                            'seed_after_restart': seed(), 'draws': draws,
                            'stubbed_helpers': [hex(a) for a in restart_stubs]})
        finally:
            u.hook_del(hook)
    return {'original_interpreter_sha256': IDENTITY, 'original_cpu': 'Unicorn M68000',
            'seed_source_calls': seed_calls, 'cases': results,
            'limitations': ['Seed source stubbed with controlled return values',
                            'Restart confirmation/display/resource/view/input helpers stubbed; no full-system restart/save/restore or CE-equivalence claim',
                            'Complete consumer interleaving and full motion scheduler not covered']}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    assert not args.output.exists()
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    result = capture(prg)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    from collections import Counter
    print(json.dumps({'original_cases': dict(Counter(c['mode'] for c in result['cases']))}))


if __name__ == '__main__':
    main()
