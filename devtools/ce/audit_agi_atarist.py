#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inventory the original KQ2 ST interpreter and execute bounded CPU contracts.

Requires Unicorn's M68000 backend. Original bytes and game data stay private.
This audits this exact interpreter, not all Atari ST AGI releases. CE comparisons
are explicit source-contract comparisons, not execution of the CE C++ handlers.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct

from extract_kq2_atarist import audit, init_resource, resource

IDENTITY = '7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e'


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter', required=True, type=Path)
    ap.add_argument('--game', required=True, type=Path)
    ap.add_argument('--output', required=True, type=Path)
    ap.add_argument('--pictures-dir', type=Path, help='Optional new private directory for all original rendered picture planes')
    args = ap.parse_args()
    if args.output.exists():
        raise SystemExit('Output must not exist')
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY, 'Unsupported interpreter'
    text_size, data_size = struct.unpack_from('>II', prg, 2)
    # PRG symbols follow initialized data; they are not loaded into BSS.
    code = prg[28:28 + text_size + data_size]
    repo = Path(__file__).resolve().parents[2]
    source = (repo / 'engines/agi/opcodes.cpp').read_text()

    def table(name):
        return re.findall(r'\{\s*"([^"]*)",\s*"([^"]*)",\s*([^}]+)\}',
                          source.split(name + '[] = {')[1].split('};')[0])

    commands, conditions = table('opCodesV1'), table('opCodesV1Cond')
    disks = [(args.game / f'kq2st{i}.img').read_bytes() for i in (1, 2)]
    report = {'interpreter_sha256': IDENTITY,
              'scope': 'Exact KQ2 ST 1.0 executable; CPU contracts and static data/source audit',
              'limitations': ['CE source formulas are not compiled-handler differential tests',
                              'Static sites include unreachable code; no computed reachability proof',
                              'No complete game or graphics/hardware fidelity certification'],
              'resource_audit': audit(disks, [True, True])}
    sites = {'commands': [], 'conditions': []}
    branches, errors = [], []
    logics = []
    directory = init_resource(disks[0], 3, True)
    for nr in range(len(directory) // 3):
        x, y, z = directory[nr * 3:nr * 3 + 3]
        if (x, y, z) == (255, 255, 255) or nr == 98:
            continue
        pos = (((x & 63) * 2 + ((y >> 1) & 1)) * 9 + (y >> 2) - 1) * 512 + ((y & 1) << 8) + z
        data = resource(disks[x >> 6 == 2], pos, True)
        end = 2 + int.from_bytes(data[:2], 'little')
        assert 2 <= end <= len(data)
        i, starts = 2, set()
        local_branches = []
        while i < end:
            starts.add(i)
            at, op = i, data[i]
            i += 1
            if op == 254:
                dest = i + 2 + int.from_bytes(data[i:i + 2], 'little', signed=True)
                local_branches.append((at, dest))
                i += 2
            elif op == 255:
                while data[i] != 255:
                    c, cat = data[i], i
                    i += 1
                    if c in (252, 253):
                        continue
                    assert 0 < c < len(conditions), (nr, cat, c)
                    n = len(conditions[c][1])
                    sites['conditions'].append({'logic': nr, 'offset': cat, 'opcode': c,
                                                'operands': list(data[i:i + n])})
                    i += n
                i += 1
                dest = i + 2 + int.from_bytes(data[i:i + 2], 'little')
                local_branches.append((at, dest))
                i += 2
            else:
                assert op < len(commands), (nr, at, op)
                n = len(commands[op][1])
                sites['commands'].append({'logic': nr, 'offset': at, 'opcode': op,
                                          'operands': list(data[i:i + n])})
                i += n
            assert i <= end, (nr, at, i, end)
        for at, dest in local_branches:
            branches.append({'logic': nr, 'offset': at, 'destination': dest})
            if dest not in starts and dest != end:
                errors.append({'logic': nr, 'offset': at, 'destination': dest})
        logics.append(nr)
    report.update(parsed_logics=logics, sites=sites, branches=branches,
                  non_instruction_branch_targets=errors)
    report['dispatch'] = []
    for kind, defs, count, base in [('commands', commands, 88, 0x798c),
                                    ('conditions', conditions, 16, 0x7b44)]:
        counts = Counter(s['opcode'] for s in sites[kind])
        for op, (name, operands, handler) in enumerate(defs):
            original = 0 < op < count
            address = (struct.unpack_from('>I', code, base + (op - (kind == 'commands')) * 4)[0]
                       if original and op else None)
            report['dispatch'].append({'kind': kind, 'opcode': op, 'name': name,
                                       'operand_count_ce': len(operands), 'ce_handler': handler.strip(),
                                       'original_dispatch': original, 'original_text_address': address,
                                       'static_sites': counts[op]})
    report['cpu_contracts'] = contracts(code)
    report['parser_contracts'] = parser_contracts(code, init_resource(disks[0], 2, True))
    report['views'] = view_inventory(disks)
    report['original_code_inventory'] = code_inventory(prg)
    palette = struct.unpack_from('>16H', code, 0x8d76)
    palette_source = (repo / 'engines/agi/palette.h').read_text().split('PALETTE_ATARI_ST[16 * 3] = {')[1].split('};')[0]
    ce_rgb = [int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]+)', palette_source)]
    report['palette'] = [{'index': i, 'original_rgb3': [(word >> 8) & 7, (word >> 4) & 7, word & 7],
                          'ce_rgb3': ce_rgb[i * 3:i * 3 + 3]} for i, word in enumerate(palette)]
    report['original_key_tables'] = {}
    for name, base in [('direction_diagonals', 0x7c3a), ('direction_numeric', 0x7c5e), ('controller', 0x7c9a)]:
        entries = []
        for at in range(base, base + 128, 4):
            key, value = struct.unpack_from('>HH', code, at)
            if not key:
                break
            entries.append({'tos_key': key, 'value': value})
        report['original_key_tables'][name] = entries
    if args.pictures_dir:
        report['original_picture_renders'] = render_pictures(code, disks, args.pictures_dir)
    report['source_sha256'] = {str(p.relative_to(repo)): hashlib.sha256(p.read_bytes()).hexdigest()
                               for p in sorted((repo / 'engines/agi').glob('*')) if p.is_file()}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({'parsed_logics': len(logics), 'command_sites': len(sites['commands']),
                      'condition_sites': len(sites['conditions']), 'bad_branch_targets': len(errors),
                      'contracts': report['cpu_contracts']['summary'],
                      'parser': report['parser_contracts']['summary']}))


def contracts(code):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_D0, UC_M68K_REG_A0, UC_M68K_REG_PC
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, code)
    cases, failures = Counter(), []

    def run(program, variables=None, objects=None, stubs=()):
        u.mem_write(0x8485, bytes(256))
        u.mem_write(0x919a, struct.pack('>I', 0x26000))
        u.mem_write(0x26000, bytes(0x420))
        u.mem_write(0x90fe, struct.pack('>I', 0x27000))
        u.mem_write(0x27000, bytes(1024))
        if variables:
            for k, v in variables.items():
                u.mem_write(0x8485 + k, bytes([v]))
        if objects:
            for k, v in objects.items():
                u.mem_write(0x26000 + k, v)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>II', 0x2ff00, 0x28000))
        u.mem_write(0x28000, bytes(program) + b'\0')
        def skip(cpu, address, size, unused):
            if address in stubs:
                sp = cpu.reg_read(UC_M68K_REG_A7)
                ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
                cpu.reg_write(UC_M68K_REG_A7, sp + 4)
                cpu.reg_write(UC_M68K_REG_PC, ret)
        hook = u.hook_add(UC_HOOK_CODE, skip) if stubs else None
        try:
            u.emu_start(0x4c, 0x2ff00, count=10000)
        finally:
            if hook is not None:
                u.hook_del(hook)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00, 'CPU instruction limit'

    def check(group, actual, expected, inputs):
        cases[group] += 1
        if actual != expected:
            failures.append({'group': group, 'inputs': inputs, 'original': actual, 'ce_source_contract': expected})

    values = (0, 1, 2, 127, 128, 249, 250, 251, 254, 255)
    for value in range(256):
        for op in (1, 2, 0x3c, 0x3d, 0x3e):
            run([op, 20], {20: value})
            expected = {1: value + (value < 250), 2: max(0, value - 1),
                        0x3c: 1, 0x3d: 0, 0x3e: value ^ 1}[op]
            check('arithmetic/unary', u.mem_read(0x8499, 1)[0], expected, [op, value])
    for a in values:
        for b in values:
            for op in range(3, 9):
                run([op, 20, b if op in (3, 5, 7) else 21], {20: a, 21: b})
                expected = b if op in (3, 4) else ((a + b) if op in (5, 6) else (a - b)) & 255
                check('arithmetic/binary', u.mem_read(0x8499, 1)[0], expected, [op, a, b])
    for speed in range(256):
        run([0x42, 20], {20: speed})
        check('speed', int.from_bytes(u.mem_read(0x9198, 2), 'big'), speed, [speed])
    for step in (0, 1, 4, 20):
        run([0x43, 1, 20, 21, step, 22], {20: 100, 21: 80, step: 7},
            {0x42 + 0x2e: struct.pack('>H', 3)})
        check('move.obj.v/step', int.from_bytes(u.mem_read(0x26042 + 0x2e, 2), 'big'), 7, [step])
    for border in (1, 2, 3, 4):
        run([0x0b, 7], {1: 3, 3: border},
            {4: struct.pack('>H', 100), 6: struct.pack('>H', 100), 0x2a: struct.pack('>H', 6)},
            stubs=(0x6770, 0x3d3a, 0x3b24, 0x6c6c, 0x5882, 0x34f6))
        expected = {1: (100, 167), 2: (0, 100), 3: (100, 37), 4: (154, 100)}[border]
        check('new.room/border', list(struct.unpack('>HH', bytes(u.mem_read(0x26004, 4)))), list(expected), [border])
    run([0x45, 20], {20: 3})
    check('get.v', int.from_bytes(u.mem_read(0x2700e, 2), 'big'), 0, [3])
    run([0x46, 20, 21], {20: 30, 21: 77})
    check('assign.v', u.mem_read(0x8485 + 30, 1)[0], 0, [30, 77])
    for x in (0, 10, 159, 255):
        for y in (0, 100, 167, 255):
            run([0x4b, 0, 1, 20], objects={4: struct.pack('>H', x), 6: struct.pack('>H', y),
                                           0x2a: b'\0\x0a', 0x42 + 0x2a: b'\0\x0a'})
            # CE returns 255 for undrawn objects, irrespective of coordinates.
            check('distance/undrawn', u.mem_read(0x8499, 1)[0], 255, [x, y])
    condition_targets = struct.unpack_from('>16I', code, 0x7b44)
    for op in range(1, 8):
        for a in values:
            for b in values:
                run([], {20: a, 21: b})
                operands = [20] if op == 7 else [20, b if op in (1, 3, 5) else 21]
                u.mem_write(0x28000, bytes(operands))
                u.reg_write(UC_M68K_REG_A0, 0x28000)
                u.reg_write(UC_M68K_REG_D0, op)
                u.reg_write(UC_M68K_REG_A7, 0x30000)
                u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
                u.emu_start(0x1e20, 0x2ff00, count=1000)
                assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
                expected = {1: a == b, 2: a == b, 3: a < b, 4: a < b,
                            5: a > b, 6: a > b, 7: a != 0}[op]
                check('conditions/comparison', bool(u.reg_read(UC_M68K_REG_D0) & 1), expected, [op, a, b])
    return {'summary': {'cases': sum(cases.values()), 'by_group': dict(cases),
                        'source_contract_mismatches': len(failures)}, 'mismatches': failures,
            'note': 'Known missing handlers compared to current no-op behavior. New-room cases stub sound stop, resource, view and display/input-reset helpers; other cases execute without helper stubs.'}


def parser_contracts(code, dictionary, extra_inputs=()):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_PC
    words, i = [], 52
    while dictionary[i] != 255:
        end = dictionary.index(0, i)
        words.append((dictionary[i:end].decode('ascii'), int.from_bytes(dictionary[end + 1:end + 3], 'little')))
        i = end + 3
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x40000)
    u.mem_write(0, code)
    u.mem_write(0x22000, dictionary)

    def skip_display(cpu, addr, size, unused):
        if addr == 0x4c52:
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
            cpu.reg_write(UC_M68K_REG_A7, sp + 4)
            cpu.reg_write(UC_M68K_REG_PC, ret)
    u.hook_add(UC_HOOK_CODE, skip_display)

    def original(text):
        u.mem_write(0x8485, bytes(256))
        u.mem_write(0x9146, bytes(160))
        u.mem_write(0x9200, bytes(128))
        u.mem_write(0x9200, text.encode('ascii') + b'\0')
        u.mem_write(0x91fa, struct.pack('>I', 0x22000))
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x4362, 0x2ff00, count=100000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00, text
        count = u.mem_read(0x848e, 1)[0]
        return list(struct.unpack('>5H', bytes(u.mem_read(0x90d6, 10))))[:count]

    def ce_source(text):
        # Literal translation of cleanUpInput + findWordInDictionary + parse loop.
        text = ''.join(c for c in text if c not in "'`-\\\"")
        text = re.sub(r'[ ,.?!();:\[\]{}]+', ' ', text).strip().lower()
        result = []
        while text:
            candidates = [(w, n) for w, n in words if text == w or text.startswith(w + ' ')]
            if candidates:
                word, word_id = max(candidates, key=lambda item: len(item[0]))
            else:
                word = text.split(' ')[0]
                # CE ignores a/i followed by a space even without a dictionary entry.
                word_id = 0 if word in ('a', 'i') and ' ' in text else -1
            if word_id != 0:
                result.append(max(0, word_id))
                if word_id == -1:
                    break
            text = text[len(word):].lstrip()
        return result

    inputs = {w for w, _ in words if len(w) <= 38}
    inputs.update(w.upper() for w, _ in words if len(w) <= 38)
    for base in ('look', 'look at tree', 'open door', 'get key', 'look at the tree'):
        inputs.update((base, '  ' + base + '  ', base.replace(' ', ','), base + '!',
                       base.replace(' ', '-'), base + ' xyzzy'))
    inputs.update(('xyzzy', 'look xyzzy', 'look tree door key boat cage', '', '123', "don't", 'i look'))
    inputs.update(extra_inputs)
    cases, mismatches = [], []
    for text in sorted(inputs):
        if len(text) > 38:
            continue
        got, expected = original(text), ce_source(text)
        case = {'input': text, 'original_ids': got, 'ce_source_ids': expected}
        cases.append(case)
        if got != expected:
            mismatches.append(case)
    return {'summary': {'dictionary_entries': len(words), 'cases': len(cases),
                        'source_contract_mismatches': len(mismatches)},
            'mismatches': mismatches, 'cases': cases,
            'limitations': 'Original parser executed; unknown-word display call stubbed. CE comparator is a source model, not compiled CE execution.'}


def resources(disks, index):
    directory = init_resource(disks[0], index, True)
    for nr in range(len(directory) // 3):
        x, y, z = directory[nr * 3:nr * 3 + 3]
        if (x, y, z) == (255, 255, 255):
            continue
        position = (((x & 63) * 2 + ((y >> 1) & 1)) * 9 + (y >> 2) - 1) * 512 + ((y & 1) << 8) + z
        yield nr, resource(disks[x >> 6 == 2], position, True)


def view_inventory(disks):
    result = []
    for nr, data in resources(disks, 5):
        loops = []
        for loop in range(data[2]):
            offset = int.from_bytes(data[5 + loop * 2:7 + loop * 2], 'little')
            assert offset < len(data)
            cels = []
            for cel in range(data[offset]):
                at = offset + int.from_bytes(data[offset + 1 + cel * 2:offset + 3 + cel * 2], 'little')
                assert at + 3 <= len(data)
                width, height, flags = data[at:at + 3]
                cursor, runs = at + 3, []
                for row in range(height):
                    pixels = 0
                    while True:
                        assert cursor < len(data), (nr, loop, cel)
                        token = data[cursor]
                        cursor += 1
                        if not token:
                            break
                        pixels += token & 15
                    # Oversized runs may be clipped by CE; inventory them, do not repair.
                    runs.append(pixels)
                cels.append({'width': width, 'height': height, 'flags': flags,
                             'oversized_rows': sum(p > width for p in runs)})
            loops.append(cels)
        result.append({'resource': nr, 'step': data[0], 'cycle': data[1], 'loops': loops})
    return {'resources': result, 'limitation': 'Structural/RLE walk using CE layout; not original sprite-composition differential execution'}


def code_inventory(prg):
    from capstone import Cs, CS_ARCH_M68K, CS_MODE_BIG_ENDIAN, CS_MODE_M68K_000
    text_size, data_size, bss_size = struct.unpack_from('>III', prg, 2)
    disassembler = Cs(CS_ARCH_M68K, CS_MODE_BIG_ENDIAN | CS_MODE_M68K_000)
    disassembler.skipdata = True
    instructions = list(disassembler.disasm(prg[28:28 + text_size], 0))
    routines = [i.address for i in instructions if i.mnemonic.startswith('link')]
    calls = []
    for i in instructions:
        if i.mnemonic.startswith(('jsr', 'bsr')):
            calls.append({'address': i.address, 'instruction': i.mnemonic, 'operand': i.op_str})
    return {'text_size': text_size, 'data_size': data_size, 'bss_size': bss_size,
            'frame_prologues': routines, 'call_sites': calls,
            'limitation': 'Linear disassembly inventory, not complete CFG or function discovery; hand-written routines may have no frame prologue'}


def render_pictures(code, disks, output):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR, UC_M68K_REG_A7, UC_M68K_REG_A6, UC_M68K_REG_PC
    output.mkdir(parents=True, exist_ok=False)
    u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0, 0x100000)
    u.mem_write(0, code)
    u.mem_write(0x902c, struct.pack('>II', 0x40000, 0x50000))
    u.mem_write(0x8d9a, struct.pack('>168H', *(160 * y for y in range(168))))
    result = []
    for nr, data in resources(disks, 4):
        u.mem_write(0x20000, data)
        u.mem_write(0x9040, struct.pack('>I', 0x20000))
        u.mem_write(0x40000, bytes([15]) * 26880)
        u.mem_write(0x50000, bytes([4]) * 26880)
        # The internal decoder uses its caller's frame for line scratch words.
        u.reg_write(UC_M68K_REG_A6, 0xee000)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0xf0000)
        u.mem_write(0xf0000, struct.pack('>I', 0xeff00))
        u.emu_start(0x45f8, 0xeff00, count=10000000)
        assert u.reg_read(UC_M68K_REG_PC) == 0xeff00, nr
        entry = {'resource': nr}
        for plane, address in [('visual', 0x40000), ('priority', 0x50000)]:
            raw = bytes(u.mem_read(address, 26880))
            assert max(raw) < 16, (nr, plane)
            (output / f'{nr:03}.{plane}').write_bytes(raw)
            entry[plane + '_sha256'] = hashlib.sha256(raw).hexdigest()
        result.append(entry)
    return {'pictures': result, 'limitation': 'Original decoder executed without display or OS calls; CE all-picture differential comparison remains outstanding'}


if __name__ == '__main__':
    main()
