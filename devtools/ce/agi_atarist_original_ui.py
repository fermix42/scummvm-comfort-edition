#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Finite protected-original UI tour through physical IKBD and real TOS console."""
from agi_atarist_original_restart import main
import hashlib
import struct
import json


def capture(args, c, report, snapshot, disks):
    base = report['program_ram_base']
    phases = []
    def ctrl(scan):
        c.command('keydown 29'); c.key(scan, frames=6); c.command('keyup 29'); c.step(60); disks()
    def record(name):
        # TOS character output can span many VBLs. A changed room byte or
        # partial footer is not a settled modal boundary.
        log = c.root/'stderr.log'
        previous, stable = log.stat().st_size, 0
        for _ in range(30):
            c.step(60); disks()
            current = log.stat().st_size
            stable = stable+1 if current == previous else 0
            previous = current
            if stable >= 3:
                break
        else:
            raise AssertionError(('Console did not settle', name))
        image = c.screenshot(name)
        value = dict(phase=name, state=snapshot(), screenshot=str(image),
                     screenshot_sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                     keyboard_mode=c.peek(base+0x8582,1)[0],
                     prefix_hex=c.peek(base+0x8467,30).split(b'\0',1)[0].hex())
        phases.append(value)
        (c.root/'ui-phases.json').write_text(json.dumps(phases, indent=2)+'\n')
        return value
    record('beach')
    # Authored debug logic99 is enabled by the phrase and following room
    # transition, as in the independently qualified native debug route.
    c.type_text('fast talk\n'); c.step(60); c.key(77)
    for _ in range(1000):
        c.step(6); disks()
        current = snapshot()
        ready = current['registration']['objects'] and current['registration']['objects'][0]['flags'] & 1
        if current['room'] == 2 and ready and not current['variables'][13]:
            break
    else:
        raise AssertionError('Authored forest transition not reached')
    c.key(77); c.step(60); disks()
    record('forest-debug-ready')
    c.key(15); c.step(60); empty = record('empty-inventory')
    c.key(28); c.step(60); ignored = record('inventory-ignored-enter')
    assert empty['screenshot_sha256'] == ignored['screenshot_sha256']
    c.key(15); c.step(60); record('inventory-return')
    ctrl(25); c.type_text('Royal\n'); c.step(60)
    prefix = record('custom-prompt')
    assert bytes.fromhex(prefix['prefix_hex']) == b'Royal'
    ctrl(20)
    mode = record('debug-keyboard')
    assert mode['keyboard_mode'] == 1
    c.type_text('get object\n'); c.step(60); record('get-object-dialog')
    c.type_text('50\n'); c.step(120); disks()
    inventory = int.from_bytes(c.peek(base+0x90fe,4),'big')
    location = int.from_bytes(c.peek(inventory+50*4+2,2),'big')
    assert location == 249, location
    record('sword-owned')
    ctrl(20)
    assert record('normal-keyboard')['keyboard_mode'] == 0
    before_view = snapshot()
    c.type_text('look sword\n'); c.step(120); disks()
    preview = record('sword-preview')
    added = set(preview['state']['loaded_views'])-set(before_view['loaded_views'])
    assert added == {142}, added
    c.key(28); c.step(120); disks(); returned = record('viewer-return')
    assert 142 not in returned['state']['loaded_views']
    c.key(15); c.step(60); record('owned-inventory')
    c.key(15); c.step(60); record('owned-inventory-return')
    assert snapshot()['room'] == 2
    report.update(result='PASS', ui_phases=phases, owned_object50_location=location,
        limitations=['Actual protected original disks,IKBD translation,author debug acquisition,console BIOS/raster and modal scripts execute without helper stubs',
            'Finite representative tour;not cycle equality or all TOS configurations;console settling uses three unchanged60VBL intervals',
            'CPU/component original comparisons and actual native UI are separately identified;this capture alone is not whole-package equivalence'])


if __name__ == '__main__':
    main(lifecycle=capture)
