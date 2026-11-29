#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original inventory/status contents and Tab-only modal return contract."""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, text as type_dialog, state, wait_for


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    rows = []
    for owned, score, ignored in itertools.product((False, True), (0, 17), (0, 0x1c000d, 0x3b0000)):
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x40000)
        u.mem_write(0, prg[28:28+text+data])
        names = b'alpha\0beta\0gamma\0'
        locations = (249, 248, 249) if owned else (0, 248, 255)
        table = b''.join(struct.pack('>HH', offset, location)
                         for offset, location in zip((12, 18, 23), locations))+names
        u.mem_write(0x20000, table)
        u.mem_write(0x90fe, struct.pack('>I', 0x20000))
        u.mem_write(0x91f8, struct.pack('>H', 3))
        u.mem_write(0x8485+6, bytes([score]))
        u.mem_write(0x8485+14, bytes([185]))
        u.mem_write(0x8fee, struct.pack('>II', 0x8f9a, 0x8f9e))
        pending = ([ignored, 0] if ignored else [])+[0x0f0009, 0]
        chunks, reads = [], []

        def hook(cpu, pc, size, unused):
            # Rendering boundaries are explicit; selection,formatting,iteration,
            # wait/translation execute. No pixel-equivalence claim is made.
            if pc not in (0x1bc0, 0x1bb8, 0x599a, 0x58ba, 0x570a, 0x3e96):
                return
            sp = cpu.reg_read(UC_M68K_REG_A7)
            ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
            if pc == 0x3e96:
                assert bytes(cpu.mem_read(sp+4, 6)) == bytes.fromhex('0001000600ff')
                value = pending.pop(0) if pending else 0
                reads.append(value)
                cpu.reg_write(UC_M68K_REG_D0, value)
            elif pc == 0x58ba:
                row, column = struct.unpack('>HH', cpu.mem_read(sp+4, 4))
                chunks.append(dict(row=row, column=column, text=''))
            elif pc == 0x570a:
                char = int.from_bytes(cpu.mem_read(sp+4, 2), 'big') & 255
                if chunks:
                    chunks[-1]['text'] += chr(char)
            cpu.reg_write(UC_M68K_REG_A7, sp+4)
            cpu.reg_write(UC_M68K_REG_PC, ret)

        u.hook_add(UC_HOOK_CODE, hook)
        u.reg_write(UC_M68K_REG_SR, 0x2000)
        u.reg_write(UC_M68K_REG_A7, 0x30000)
        u.mem_write(0x30000, struct.pack('>I', 0x2ff00))
        u.emu_start(0x67a4, 0x2ff00, count=1000000)
        assert u.reg_read(UC_M68K_REG_PC) == 0x2ff00
        assert bytes(u.mem_read(0x20000, len(table))) == table
        rows.append(dict(owned=owned, score=score, maximum=185, ignored_key=ignored,
                         display=chunks, bios_reads=reads, inventory_preserved=True))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'game', 'reuse-original', 'inventory-original'):
        ap.add_argument('--'+name, type=Path)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    a.artifacts.mkdir(parents=True, exist_ok=False)
    result = dict(original_interpreter_sha256=IDENTITY, rows=capture(prg) if not a.reuse_original else [],
                  limitations=['Actual67a4 content/format/ownership iteration and25dc/3660 translated wait; fixed synthetic three-entry decoded inventory',
                               'Display backup/restore1bc0/1bb8,color599a,cursor58ba and570a sink supplied; console BIOS supplies fixed raw keys',
                               'Functional content and Tab-only return,not original raster/layout or raw resource loading; all85 real inventory data separatelyF54'])
    if a.reuse_original:
        result = json.loads(a.reuse_original.read_text())
        assert result['original_interpreter_sha256'] == IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(result, indent=2)+'\n')
    if not a.exe:
        print('Original inventory UI cases', len(result['rows']))
        print(result['rows'][-1]['display'])
        return
    assert a.game and a.extra and a.inventory_original
    data = json.loads(a.inventory_original.read_text())
    assert data['original_interpreter_sha256'] == IDENTITY
    named = [(nr, bytes.fromhex(item['name']).decode('latin1'))
             for nr, item in enumerate(data['result']['objects']) if item['name']][:2]
    assert len(named) == 2
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    phases = []
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)

        def check_inventory(expected, score):
            before = state(c)
            key(c, 9, 9)
            opened = wait_for(c, lambda s: 'st_inventory' in s, seconds=2)
            inventory = opened['st_inventory']
            assert inventory['owned_count'] == len(expected)
            assert (inventory['score'], inventory['maximum']) == (score, 185)
            assert (inventory['foreground'], inventory['background']) == (9, 0)
            if expected:
                actual = [(item['object'], item['name']) for item in inventory['entries']]
                assert actual == expected, (actual, expected)
                assert [(item['row'], item['column']) for item in inventory['entries']] == [(7, 0), (7, 20)]
            else:
                assert [(item['name'], item['row'], item['column']) for item in inventory['entries']] == [('nothing', 7, 16)]
            for code, ascii in ((13, 13), (282, 0)):
                key(c, code, ascii)
                time.sleep(.15)
                held = state(c)
                assert held.get('st_inventory') == inventory
                assert held['cycles_completed'] == opened['cycles_completed']
                assert held['sound_enabled'] == opened['sound_enabled']
            time.sleep(2.1)  # Let the previous screenshot notification clear.
            c.command('screenshot')
            key(c, 9, 9)
            closed = wait_for(c, lambda s: 'st_inventory' not in s and s['cycles_completed'] > opened['cycles_completed'], seconds=2)
            assert closed['object_locations'] == before['object_locations']
            assert closed['v1_variables'][6] == score
            phases.append(dict(expected=expected, score=score, display=inventory,
                               ignored_enter_function=True, tab_returned=True, inventory_preserved=True))

        check_inventory([], 0)
        # The authored debug interface supplies real inventory ownership and score.
        say(c, 'fast talk')
        c.command('advance', frames=2)
        key(c, 275)
        wait_for(c, lambda s: s['room'] == 2 and s['inner_loop'] == -1, seconds=20)
        key(c, 275)
        c.command('advance', frames=2)
        for nr, name in named:
            say(c, 'get object')
            wait_for(c, lambda s: s['inner_loop'] == 1)
            type_dialog(c, str(nr))
            key(c, 13, 13)
            wait_for(c, lambda s: s['inner_loop'] == -1 and s['object_locations'][nr] == 249)
        say(c, 'set flag')
        wait_for(c, lambda s: s['inner_loop'] == 1)
        serial = state(c)['print_serial']
        type_dialog(c, '6')
        key(c, 13, 13)
        wait_for(c, lambda s: s['inner_loop'] == 1 and s['print_serial'] > serial)
        type_dialog(c, '17')
        key(c, 13, 13)
        wait_for(c, lambda s: s['inner_loop'] == -1 and s['v1_variables'][6] == 17)
        check_inventory(named, 17)
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    report = dict(result='PASS', exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                  original_inventory_sha256=hashlib.sha256(a.inventory_original.read_bytes()).hexdigest(),
                  phases=phases, limitations=result['limitations']+[
                      'Native actual game inventory acquired through authored debug commands; real names independentlyF54',
                      'Read-only diagnostics describe actual drawn entry array; screenshots verify visible score/heading/items; no full-raster equality'])
    (a.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS empty/owned inventory contents,score,max,Tab-only modal return and state preservation')


if __name__ == '__main__':
    main()
