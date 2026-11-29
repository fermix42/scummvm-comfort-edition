#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare every 16-bit input state of original and compiled CE RNG kernels.

Each fixed table entry is output byte, resulting state (big endian), raw draw
count. No Python recurrence supplies expectations. This is finite kernel
qualification, not exhaustive interpreter/scheduler qualification.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, state
from test_kq2_atarist_rng_lifecycle import original_advance


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x28000, bytes([0x13, 20, 0]))
    draws = 0

    def count_raw(cpu, address, size, unused):
        nonlocal draws
        draws += 1
    u.hook_add(UC_HOOK_CODE, count_raw, begin=0x4daa, end=0x4daa)
    tables = {}
    for mode, address in (('raw', 0x4daa), ('script', 0x4c), ('direction', 0x700c)):
        table = bytearray()
        for seed in range(65536):
            u.mem_write(0x9048, struct.pack('>H', seed))
            u.reg_write(UC_M68K_REG_SR, 0x2000)
            u.reg_write(UC_M68K_REG_A7, 0x30000)
            u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x28000))
            draws = 0
            u.emu_start(address, 0x2ff00, count=10000)
            assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00 and 0 < draws <= 255
            value = u.mem_read(0x8499, 1)[0] if mode == 'script' else u.reg_read(UC_M68K_REG_D0) & 255
            table.extend(bytes([value]) + bytes(u.mem_read(0x9048, 2)) + bytes([draws]))
        tables[mode] = bytes(table)
    return tables


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--reuse-original', type=Path)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    if args.reuse_original:
        cached = json.loads(args.reuse_original.read_text())
        assert cached['original_interpreter_sha256'] == IDENTITY and cached['input_states'] == 65536
        assert cached['kernels'] == ['raw', 'script', 'direction'] and cached['comparisons'] == 196608
        expected = {mode: (args.reuse_original.parent / f'{mode}.original.bin').read_bytes() for mode in cached['kernels']}
        assert all(len(table) == 65536 * 4 and hashlib.sha256(table).hexdigest() == cached['table_sha256'][mode] for mode, table in expected.items())
    else:
        expected = capture(prg)
    for mode, table in expected.items():
        (args.artifacts / f'{mode}.original.bin').write_bytes(table)
    original = {'original_interpreter_sha256': IDENTITY, 'input_states': 65536,
                'kernels': list(expected), 'comparisons': 196608,
                'table_sha256': {mode: hashlib.sha256(table).hexdigest() for mode, table in expected.items()},
                'maximum_draws': {mode: max(table[3::4]) for mode, table in expected.items()}, 'stubbed_helpers': []}
    (args.artifacts / 'original.json').write_text(json.dumps(original, indent=2) + '\n')
    if args.original_only:
        print(json.dumps(original))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        before = state(c)
        rejected = c.command('agi_fixtures', cases=[{'kind': 'rng_all_states'}, {'kind': 'rng_all_states'}], check=False)
        assert not rejected['ok']
        result = c.command('agi_fixtures', cases=[{'kind': 'rng_all_states'}])['results'][0]
        after = state(c)
        native_draws = after['st_rng_draws'] - before['st_rng_draws']
        assert after['st_rng_seed'] == original_advance(prg, before['st_rng_seed'], native_draws), 'Fixture leaked RNG state'
        c.close()
    except BaseException:
        c.abort()
        raise
    mismatch, first, summaries = 0, None, []
    for mode, wanted in expected.items():
        actual = bytes.fromhex(result[mode])
        assert len(actual) == len(wanted) == 65536 * 4
        (args.artifacts / f'{mode}.ce.bin').write_bytes(actual)
        failures = [seed for seed in range(65536) if wanted[seed * 4:seed * 4 + 4] != actual[seed * 4:seed * 4 + 4]]
        mismatch += len(failures)
        if failures and first is None:
            at = failures[0] * 4
            first = {'mode': mode, 'seed': failures[0], 'original': list(wanted[at:at + 4]), 'ce': list(actual[at:at + 4])}
        summaries.append({'mode': mode, 'input_states': 65536, 'mismatches': len(failures),
                          'original_sha256': hashlib.sha256(wanted).hexdigest(),
                          'ce_sha256': hashlib.sha256(actual).hexdigest(), 'maximum_draws': max(actual[3::4])})
    report = {'result': 'MISMATCH' if mismatch else 'PASS', 'input_states': 65536, 'kernels': 3,
              'comparisons': 196608, 'mismatches': mismatch, 'first_divergence': first, 'tables': summaries,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'live_rng_restored': True, 'intervening_native_draws': native_draws,
              'limitations': ['Internal input state, output, next state and bounded raw-draw count; host entropy separate',
                              'Does not establish full consumer scheduling/interleaving or whole-interpreter fidelity']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    if mismatch:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
