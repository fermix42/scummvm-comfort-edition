#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe original save payload ranges with file operations stubbed.

No original bytes are published. This captures the serializer's calls, not
filesystem behavior, restore semantics or compiled CE equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A6, UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0
    text, data = struct.unpack_from('>II', prg, 2)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, prg[28:28 + text + data])
    u.mem_write(0x919a, struct.pack('>I', 0x26000))
    u.mem_write(0x90fe, struct.pack('>I', 0x27000))
    u.mem_write(0x91f0, struct.pack('>HH', 66 * 16, 128))
    u.mem_write(0x9048, struct.pack('>H', 0x1234))
    registry_before = struct.pack('>H', 2) + b''.join(struct.pack('>I', 0 if n is None else 0x26000 + 66*n)
        for n in (0, 2, 1, 2, 3, None, None, None))
    u.mem_write(0x86fc, registry_before[:2])
    u.mem_write(0x8712, registry_before[2:])
    movement_before = dict(direction=7, key_direction=3, active=1, rectangle=[31, 99, 103, 110])
    u.mem_write(0x8581, bytes([7])); u.mem_write(0x8583, bytes([1]))
    u.mem_write(0x8708, bytes([3]))
    u.mem_write(0x870a, struct.pack('>hhhh', *movement_before['rectangle']))
    writes = []
    payloads, reads = [], []
    restoring = False

    def file_helper(cpu, address, size, unused):
        if address not in (0x637e, 0x5d54, 0x5bbc, 0x605e, 0x5a4c, 0x59e2):
            return
        sp = cpu.reg_read(UC_M68K_REG_A7)
        ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
        result = 0x25000 if address in (0x637e, 0x5d54) else 0
        if address == 0x5bbc:
            pointer, length = struct.unpack('>IH', bytes(cpu.mem_read(sp + 8, 6)))
            writes.append({'source': hex(pointer), 'length': length,
                           'includes_rng_seed': pointer <= 0x9048 < pointer + length})
            payloads.append(bytes(cpu.mem_read(pointer, length)))
        elif address == 0x5d54 and restoring:
            # Successful original file-header read; payload I/O below is
            # supplied from the actual original serializer capture.
            cpu.mem_write(cpu.reg_read(UC_M68K_REG_A6) - 0x1fd, b'\xff')
        elif address in (0x5a4c, 0x59e2):
            pointer, length_pointer = struct.unpack('>II', bytes(cpu.mem_read(sp + 8, 8)))
            payload = payloads[len(reads)]
            cpu.mem_write(pointer, payload)
            cpu.mem_write(length_pointer, struct.pack('>H', len(payload)))
            reads.append({'destination': hex(pointer), 'length': len(payload),
                          'includes_rng_seed': pointer <= 0x9048 < pointer + len(payload)})
            result = len(payload)
        cpu.reg_write(UC_M68K_REG_D0, result)
        cpu.reg_write(UC_M68K_REG_A7, sp + 4)
        cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, file_helper)
    u.reg_write(UC_M68K_REG_SR, 0x2000)
    u.reg_write(UC_M68K_REG_A7, 0x30000)
    u.mem_write(0x30000, struct.pack('>IH', 0x2ff00, 0))
    u.emu_start(0x54dc, 0x2ff00, count=100000)
    assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    assert u.reg_read(UC_M68K_REG_D0) & 0xffff == 0
    assert len(writes) == 3
    seed_after_save = int.from_bytes(u.mem_read(0x9048, 2), 'big')
    # Disturb count and every slot after saving; actual payload read must restore them.
    u.mem_write(0x86fc, bytes(2))
    u.mem_write(0x8712, bytes(32))
    u.mem_write(0x8708, bytes(1)); u.mem_write(0x8581, bytes(1)); u.mem_write(0x8583, bytes(1)); u.mem_write(0x870a, bytes(8))
    restoring = True
    u.mem_write(0x9048, struct.pack('>H', 0xabcd))
    u.reg_write(UC_M68K_REG_A7, 0x30000)
    u.mem_write(0x30000, struct.pack('>IH', 0x2ff00, 0))
    u.emu_start(0x4fb4, 0x2ff00, count=100000)
    assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
    assert u.reg_read(UC_M68K_REG_D0) & 0xffff == 0 and len(reads) == 3
    registry_after = bytes(u.mem_read(0x86fc, 2)) + bytes(u.mem_read(0x8712, 32))
    assert registry_after == registry_before
    movement_after = dict(direction=u.mem_read(0x8581,1)[0], key_direction=u.mem_read(0x8708,1)[0], active=u.mem_read(0x8583,1)[0], rectangle=list(struct.unpack('>hhhh',bytes(u.mem_read(0x870a,8)))))
    assert movement_after == movement_before
    return {'movement_before': movement_before, 'movement_after': movement_after, 'registration_count_and_all_slots_restored': True,
            'registration_active_count': 2, 'registration_slots': [0, 2, 1, 2, 3, None, None, None],
            'original_interpreter_sha256': IDENTITY, 'routine': '0x54dc',
            'writes': writes, 'seed_after_save': seed_after_save,
            'restore_routine': '0x4fb4', 'reads': reads,
            'seed_before_restore': 0xabcd,
            'seed_after_restore': int.from_bytes(u.mem_read(0x9048, 2), 'big'),
            'limitations': ['Filename generation, file create/write/close stubbed',
                            'Synthetic valid object/inventory buffer sizes',
                            'Restore header and payload file reads stubbed with original serialized bytes',
                            'Does not qualify post-restore resource rebuild or full-system persistence']}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    assert not args.output.exists()
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    result = capture(prg)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
