#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original relocation $27c8 with compiled CE fixPosition.

Original validity/collision/priority execute without helper stubs. Fixed clear,
black-obstacle, trigger and registered-collision scenes; bounded valid shapes.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY, view_inventory
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x80000)
    u.mem_write(0,prg[28:28+text+data])
    u.mem_write(0x9030,struct.pack('>I',0x50000))
    u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
    u.mem_write(0x919a,struct.pack('>I',0x26000))
    u.mem_write(0x8712,struct.pack('>III',0x26000,0x26042,0x26084))
    u.mem_write(0x86fc,struct.pack('>H',3))
    results=[]
    for case in cases:
        plane=bytearray([4]*26880)
        if case['resource'] in (1,2):
            for y in range(98,103):
                plane[y*160+75:y*160+91]=bytes([0 if case['resource']==1 else 2])*16
        u.mem_write(0x50000,bytes(plane))
        u.mem_write(0x26000,bytes(66*3))
        for n in range(3): u.mem_write(0x26000+n*66+2,struct.pack('>H',n))
        ptr=0x26000 if case['ego'] else 0x26042
        obj=bytearray(66)
        struct.pack_into('>HHH',obj,2,0 if case['ego'] else 1,case['candidate_x']&65535,case['candidate_y'])
        struct.pack_into('>I',obj,0x1a,0x20000)
        struct.pack_into('>HHHH',obj,0x26,case['candidate_x']&65535,case['candidate_y'],case['width'],case.get('height',32))
        struct.pack_into('>HH',obj,0x3a,4,1 | (0 if case.get('value',0) else 4) | (8 if case.get('ignore_horizon',0) else 0))
        u.mem_write(ptr,bytes(obj))
        u.mem_write(0x20000,bytes([case['width']]))
        other=bytearray(66)
        struct.pack_into('>HHH',other,2,2,80,100)
        struct.pack_into('>H',other,0x28,100)
        struct.pack_into('>H',other,0x2a,10)
        struct.pack_into('>H',other,0x3c,1 if case['resource']==3 else 0)
        u.mem_write(0x26084,bytes(other))
        u.mem_write(0x8706,struct.pack('>H',36))
        u.mem_write(0x8489,bytes([17])); u.mem_write(0x848f,bytes([23]))
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x70000)
        u.mem_write(0x70000,struct.pack('>II',0x6ff00,ptr))
        u.emu_start(0x27c8,0x6ff00,count=2000000)
        assert u.reg_read(UC_M68K_REG_PC)==0x6ff00, case
        x,y=struct.unpack('>hh',u.mem_read(ptr+4,4))
        results.append(dict(x=x,y=y,water=u.mem_read(0x8489,1)[0],trigger=u.mem_read(0x848f,1)[0]))
        assert bytes(u.mem_read(0x50000,26880))==plane
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--shape-boundaries',action='store_true')
    ap.add_argument('--reuse-original',type=Path)
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='fix_position',candidate_x=x,candidate_y=y,width=w,ego=ego,resource=scenario)
        for x,y,w,ego,scenario in itertools.product(
            (-1,0,1,74,80,90,110,153,159,160),(35,36,37,100,167,168),
            (1,6,49),(0,1),range(4))]
    if args.shape_boundaries:
        disks=[(args.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
        views=view_inventory(disks)
        shapes=sorted({(c['width'],c['height']) for v in views['resources'] for loop in v['loops'] for c in loop})
        assert len(shapes)==178
        cases=[dict(kind='fix_position',candidate_x=x,candidate_y=y,width=w,height=h,ego=ego,resource=scene,ignore_horizon=ignore,value=auto)
            for w,h in shapes for x,y in ((0,35),(80,36),(80,100),(160-w,167),(159,168))
            for ego,scene,ignore,auto in itertools.product((0,1),range(4),(0,1),(0,1))]
    if args.reuse_original:
        saved=json.loads(args.reuse_original.read_text())
        assert saved['original_interpreter_sha256']==IDENTITY and saved['cases']==cases
        assert not any((args.reuse_original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
        expected=saved['results']
    else: expected=capture(prg,cases)
    # Guard the independent oracle scene: original drawn bit is1, not update16.
    collision=[r for c,r in zip(cases,expected) if c['candidate_x']==80 and
        c['candidate_y']==100 and c['width']==6 and c['resource']==3]
    assert (len(collision)==2 if not args.shape_boundaries else len(collision)>2) and all((r['x'],r['y'])!=(80,100) for r in collision)
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,
        original_interpreter_sha256=IDENTITY,stubbed_helpers=[]),indent=2)+'\n',encoding='utf-8')
    if args.original_only:
        print(json.dumps(dict(original_relocations=len(cases))))
        return
    assert args.exe
    c=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve())
    actual=[]
    try:
        c.launch(args.game.resolve(),'atari','kq2','agi')
        enter_game(c)
        for start in range(0,len(cases),128):
            actual.extend(c.command('agi_fixtures',cases=cases[start:start+128])['results'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual)==len(expected)==len(cases)
    comparisons=[dict(input=case,original=want,ce={k:got[k] for k in want},equal=all(got[k]==v for k,v in want.items()))
        for case,want,got in zip(cases,expected,actual)]
    failures=[x for x in comparisons if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',relocation_cases=len(cases),mismatches=len(failures),
        first_divergence=failures[0] if failures else None,original_interpreter_sha256=IDENTITY,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,
        limitations=['178 actual cel shapes/selected boundaries, ignored horizon and automatic/fixed priorities' if args.shape_boundaries else 'Selected coordinates, widths1/6/49, height32, fixed priority4, horizon36',
            'Four synthetic priority/collision scenes; no full motion/rendering/cycle integration',
            'All searches must return within original instruction budget; no impossible-position cases'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
