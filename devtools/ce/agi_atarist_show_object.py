#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original actual-content object preview geometry,planes and restoration oracle."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import time
from audit_agi_atarist import IDENTITY, resources
from agi_atarist_frames_differential import logical, rle
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, text, state, wait_for


def capture(prg, disks, ids):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_A6, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text, data = struct.unpack_from('>II', prg, 2)
    views = dict(resources(disks, 5))
    results = []
    for nr in ids:
        u = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
        u.mem_map(0, 0x100000)
        u.mem_write(0, prg[28:28+text+data])
        for vector, target in ((0x33c0, 0x7404), (0x33c6, 0x748c), (0x33cc, 0x74d8), (0x33d2, 0x758c)):
            u.mem_write(vector+2, struct.pack('>I', target))
        u.mem_write(0x902c, struct.pack('>III', 0x40000, 0x50000, 0x50000+26880))
        u.mem_write(0x842a, struct.pack('>I', 0x70000))
        u.mem_write(0x8d9a, struct.pack('>168H', *(160*y for y in range(168))))
        u.mem_write(0x919a, struct.pack('>I', 0x26000))
        u.mem_write(0x8706, struct.pack('>H', 36))
        u.mem_write(0x7b35, b'\1')
        u.mem_write(0x90fa, struct.pack('>I', 0x20000))
        u.mem_write(0x90c2, struct.pack('>I', 0x60000))
        u.mem_write(0x30000, views[nr])
        u.mem_write(0x8732+nr*4, struct.pack('>I', 0x30000))
        u.mem_write(0x8fee, struct.pack('>II', 0x8f9e, 0x8f9e))
        observed, chars, bios = {}, [], []

        def planes():
            return dict(visual=rle(logical(u, 0x40000)),
                        priority=rle(bytes(u.mem_read(0x50000, 26880))))

        def hook(cpu, pc, size, unused):
            if pc == 0x6578:
                obj = cpu.reg_read(UC_M68K_REG_A6)-66
                observed.update(planes())
                observed['object'] = {name: int.from_bytes(cpu.mem_read(obj+offset, 2), 'big', signed=True)
                                      for name, offset in (('x', 4), ('y', 6), ('width', 42), ('height', 44))}
            elif pc == 0x2798:
                observed['wait_calls'] = observed.get('wait_calls', 0)+1
            elif pc in (0x570a, 0x3e96):
                sp = cpu.reg_read(UC_M68K_REG_A7)
                ret = int.from_bytes(cpu.mem_read(sp, 4), 'big')
                if pc == 0x570a:
                    chars.append(int.from_bytes(cpu.mem_read(sp+4, 2), 'big') & 255)
                else:
                    assert bytes(cpu.mem_read(sp+4, 6)) == bytes.fromhex('0001000600ff')
                    # Flush/poll batches alternate empty and Enter; actual key
                    # translation and wait routines execute without replacements.
                    value = 0 if len(bios) % 2 == 0 else 0x1c000d
                    bios.append(value)
                    cpu.reg_write(UC_M68K_REG_D0, value)
                cpu.reg_write(UC_M68K_REG_A7, sp+4)
                cpu.reg_write(UC_M68K_REG_PC, ret)

        u.hook_add(UC_HOOK_CODE, hook)

        def call(pc, args=b''):
            u.reg_write(UC_M68K_REG_SR, 0x2000)
            u.reg_write(UC_M68K_REG_A7, 0xf0000)
            u.mem_write(0xf0000, struct.pack('>I', 0xeff00)+args)
            u.emu_start(pc, 0xeff00, count=2000000)
            assert u.reg_read(UC_M68K_REG_PC) == 0xeff00, (nr, hex(u.reg_read(UC_M68K_REG_PC)))

        call(0x1bec)
        u.mem_write(0x40000, struct.pack('>4H', 65535, 65535, 0, 0)*(26880//8))
        u.mem_write(0x50000, bytes([4])*26880)
        before = planes()
        call(0x640e, struct.pack('>H', nr))
        assert 'visual' in observed, nr
        observed.update(resource=nr, final=planes(), restored=planes() == before,
                        console=bytes(chars).decode('latin1'), bios_reads=bios,
                        cache_preserved=int.from_bytes(u.mem_read(0x8732+nr*4, 4), 'big') == 0x30000,
                        heap_after=int.from_bytes(u.mem_read(0x90fa, 4), 'big'))
        results.append(observed)
    return results


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'game', 'audit', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    for name in ('exe', 'extra', 'reuse-original'):
        ap.add_argument('--'+name, type=Path)
    ap.add_argument('--live-ui', action='store_true')
    ap.add_argument('--filter-keys', action='store_true')
    ap.add_argument('--resume', choices=('enter', 'escape'), default='enter')
    ap.add_argument('--page-original', type=Path)
    ap.add_argument('--modal-original', type=Path)
    ap.add_argument('--numeric-filter', action='store_true')
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    audit = json.loads(a.audit.read_text())
    assert audit['interpreter_sha256'] == IDENTITY
    ids = sorted({site['operands'][0] for site in audit['sites']['commands'] if site['opcode'] == 78})
    assert len(ids) == 36
    a.artifacts.mkdir(parents=True, exist_ok=False)
    disks = [(a.game/f'kq2st{i}.img').read_bytes() for i in (1, 2)]
    rows = capture(prg, disks, ids) if not a.reuse_original else []
    report = dict(original_interpreter_sha256=IDENTITY,
                  audit_sha256=hashlib.sha256(a.audit.read_bytes()).hexdigest(), results=rows,
                  limitations=['Actual640e,heap/metadata/real16color blitter/save/restore and translated waits execute',
                               'Actual36 statically referenced view resources preloaded in cache; no disk/cache-miss claim or runtime reachability proof',
                               '570a character sink and console BIOS key source; no physical console paging/raster claim from sink',
                               'Zero-initialized isolated stack; deterministic fixed-priority temporary flags,not arbitrary caller memory'])
    if a.reuse_original:
        report = json.loads(a.reuse_original.read_text())
        assert report['original_interpreter_sha256'] == IDENTITY
        assert [row['resource'] for row in report['results']] == ids
    (a.artifacts/'original.json').write_text(json.dumps(report, indent=2)+'\n')
    if not a.exe:
        print('Original viewer cases', len(rows), 'restored', sum(row['restored'] for row in rows))
        print('First placement', rows[0]['resource'], rows[0]['object'])
        return
    assert a.extra
    if not a.live_ui:
        c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
        comparisons = []
        footer = prg[28+0x82c6:].split(b'\0', 1)[0].decode('latin1')+'\r'
        try:
            c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
            enter_game(c)
            for original in report['results']:
                assert original['console'].endswith(footer)
                body = original['console'][:-len(footer)]
                for preload in (0, 1):
                    got = c.command('agi_fixtures', cases=[dict(kind='object_preview',
                        resource=original['resource'], flags=preload)])['results'][0]
                    want = {name: original[name] for name in ('visual', 'priority', 'object', 'final')}
                    want.update(text_hex=body.replace('\r', '\n').encode('latin1').hex(),
                                cache_after=bool(preload))
                    comparisons.append(dict(resource=original['resource'], preloaded=preload,
                        original=want, ce={name: got[name] for name in want},
                        equal=all(got[name] == value for name, value in want.items())))
            c.close()
        except BaseException:
            c.abort()
            raise
        failed = [row for row in comparisons if not row['equal']]
        summary = dict(result='MISMATCH' if failed else 'PASS', cases=len(comparisons),
                       mismatches=len(failed), comparisons=comparisons,
                       exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                       limitations=report['limitations']+[
                           'Native actual production begin/end preview helpers and shared text formatter; no native modal wait in this fixture',
                           'Original cached rendering cases reused for native fresh/cached rendering; original cache-miss cleanup established by static6628..663c,not CPU resource I/O',
                           'Actual authored native viewer/pixel/modal integration is a separate --live-ui run'])
        (a.artifacts/'summary.json').write_text(json.dumps(summary, indent=2)+'\n')
        print(summary['result'], len(comparisons), len(failed))
        if failed:
            print('First divergence', failed[0]['resource'], failed[0]['preloaded'],
                  [name for name in failed[0]['original'] if failed[0]['original'][name] != failed[0]['ce'][name]])
            raise SystemExit(1)
        return
    c = Client(a.exe.resolve(), a.artifacts/'run', a.extra.resolve())
    try:
        c.launch(a.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        say(c, 'fast talk')
        c.command('advance', frames=2)
        key(c, 275)
        wait_for(c, lambda s: s['room'] == 2 and s['inner_loop'] == -1, seconds=20)
        key(c, 275)
        c.command('advance', frames=2)
        say(c, 'get object')
        wait_for(c, lambda s: s['inner_loop'] == 1)
        text(c, '50')
        key(c, 13, 13)
        wait_for(c, lambda s: s['inner_loop'] == -1 and s['object_locations'][50] == 249)
        before = state(c)
        say(c, 'look sword')
        during = wait_for(c, lambda s: s['cycles_started'] > s['cycles_completed'] and
            set(s['st_loaded_views'])-set(before['st_loaded_views']), seconds=3)
        added = set(during['st_loaded_views'])-set(before['st_loaded_views'])
        assert len(added) == 1
        resource = added.pop()
        screenshots = a.artifacts/'run/screenshots'
        previous = set(screenshots.glob('*.png'))
        c.command('screenshot')
        picture = (set(screenshots.glob('*.png'))-previous).pop()
        filters = []
        history_failed = False
        history_reference = None
        if a.page_original:
            page_original=json.loads(a.page_original.read_text())
            assert page_original['original_interpreter_sha256']==IDENTITY
            history_reference=next(row for row in page_original['rows'] if row['caller']=='viewer-footer' and row['name']=='arrow')
            assert during['st_key_direction']==during['st_input_direction']==0
        expected_history=during['st_key_direction']
        modal_rows=None
        if a.modal_original:
            modal=json.loads(a.modal_original.read_text());assert modal['original_interpreter_sha256']==IDENTITY
            modal_rows=modal['rows'];assert len(modal_rows)==144
        if a.filter_keys:
            keys=[(97,97),(32,32),(273,0),(282,0),(9,9),(99,3),(101,5),(115,19),(112,16),(116,20)]
            if a.numeric_filter:
                assert modal_rows
                keys.extend((ord(char),ord(char)) for char in '8963214705')
            for code, ascii in keys:
                key(c,code,ascii);time.sleep(.1);held=state(c)
                retained=resource in held['st_loaded_views'] and held['cycles_completed']==during['cycles_completed']
                filters.append(dict(key=code,ascii=ascii,retained_modal=retained,
                    keyboard_history=held['st_key_direction'],input_direction=held['st_input_direction']))
                if history_reference:
                    if code==273:expected_history=history_reference['keyboard_history']
                    if a.numeric_filter and ascii in b'89632147':
                        index={56:0,57:1,54:2,51:3,50:4,49:5,52:6,55:7}[ascii]
                        expected_history=next(row['keyboard_history'] for row in modal_rows if row['caller']=='viewer-footer' and row['key_index']==index and row['previous']==expected_history)
                    filters[-1]['expected_keyboard_history']=expected_history
                    filters[-1]['history_equal']=held['st_key_direction']==expected_history and held['st_input_direction']==history_reference['input_direction']
                    history_failed=history_failed or not filters[-1]['history_equal']
                if not retained:break
        filter_failed=any(not row['retained_modal'] for row in filters)
        if filter_failed:
            after=state(c);acknowledgements=0
        else:
            for acknowledgements in range(1, 5):
                resume=13 if a.resume=='enter' else 27
                key(c, resume, resume)
                time.sleep(.1)
                after = state(c)
                if after['cycles_completed'] > during['cycles_completed']:
                    break
            else:
                raise AssertionError('Viewer did not return after four acknowledgements')
        post_modal = None
        if history_reference and not filter_failed:
            stop={1:(273,0),2:(57,57),3:(275,0),4:(51,51),5:(274,0),6:(49,49),7:(276,0),8:(55,55)}
            assert expected_history in stop
            key(c,*stop[expected_history]);c.command('advance',frames=2);after=state(c)
            post_modal=dict(keyboard_history=after['st_key_direction'],input_direction=after['st_input_direction'],
                equal=after['st_key_direction']==after['st_input_direction']==0)
            history_failed=history_failed or not post_modal['equal']
        c.close()
    except BaseException:
        c.abort()
        raise
    from PIL import Image
    image = Image.open(picture).convert('RGB')
    assert image.width == 640 and image.height in (400, 480)
    palette = [[((word >> shift) & 7)*255//7 for shift in (8, 4, 0)]
               for word in struct.unpack_from('>16H', prg, 28+0x8d76)]
    colors = image.getcolors(100000)
    assert colors is not None
    indices = {color: min(range(16), key=lambda n: sum((palette[n][channel]-color[channel])**2
               for channel in range(3))) for _, color in colors}
    expected = next(row for row in report['results'] if row['resource'] == resource)
    plane = bytearray()
    for at in range(0, len(expected['visual']), 6):
        plane.extend(bytes([int(expected['visual'][at+4:at+6], 16)])*int(expected['visual'][at:at+4], 16))
    assert len(plane) == 160*168
    differences = []
    for y in range(118, 168):
        for x in range(64, 94):
            actual = indices[image.getpixel((x*4+1, int((y+.5)*image.height/200)))]
            want = plane[y*160+x]
            if actual != want:
                differences.append([x, y, want, actual])
    cache_retained = resource in after['st_loaded_views']
    summary = dict(result='MISMATCH' if differences or cache_retained or filter_failed or history_failed else 'PASS',
                   resource=resource, compared_panel_pixels=1500, mismatches=len(differences),
                   first_differences=differences[:10], newly_loaded_cache_retained=cache_retained,
                   acknowledgements=acknowledgements,
                   ignored_key_checks=filters,resume=a.resume,
                   post_modal_same_arrow=post_modal,
                   exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                   screenshot=str(picture.resolve()), before=before, during=during, after=after,
                   limitations=report['limitations']+['Native authored get-object50/look-sword; fixed full30x50 preview crop,no mismatch-derived masks',
                       'Palette-normalized pixel centers,not RGB/hardware raster equality; cache-miss cleanup original static branch6628..663c,not CPU resource I/O'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary, indent=2)+'\n')
    print(summary['result'], resource, 'panel differences', len(differences), 'new cache retained', cache_retained)
    if differences or cache_retained or filter_failed or history_failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
