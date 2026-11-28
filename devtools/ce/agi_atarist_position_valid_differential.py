#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original position-validity predicate with compiled production CE.

No collision, priority, fix-position search or movement-loop helper is stubbed:
none is called by this predicate. This is predicate coverage only.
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
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x40000)
    u.mem_write(0,prg[28:28+text+data])
    results=[]
    for case in cases:
        obj=bytearray(66)
        struct.pack_into('>hh',obj,4,case['x_word'],case['y_word'])
        struct.pack_into('>HH',obj,0x2a,case['width'],case['height'])
        struct.pack_into('>H',obj,0x3c,8 if case['ignore_horizon'] else 0)
        u.mem_write(0x26000,bytes(obj))
        u.mem_write(0x8706,struct.pack('>H',case['horizon']))
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x30000)
        u.mem_write(0x30000,struct.pack('>II',0x2ff00,0x26000))
        u.emu_start(0x293c,0x2ff00,count=1000)
        assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
        result=u.reg_read(UC_M68K_REG_D0)&65535
        assert result in (0,1)
        assert bytes(u.mem_read(0x26000,66))==obj
        results.append(dict(valid=bool(result),object_unchanged=True))
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--actual-cel-shapes',action='store_true')
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='position_valid',x_word=x,y_word=y,width=w,height=h,horizon=z,ignore_horizon=ignore)
        for x,y,(w,h),z,ignore in itertools.product(
            (-32768,-256,-1,0,1,80,149,150,158,159,160,255,511,32760,32767),
            (-32768,-256,-169,-168,-100,-20,-1,0,1,19,20,35,36,37,167,168,255,511,32767),
            ((0,0),(1,1),(10,20),(150,100),(159,167),(160,168),(255,255)),
            (0,36,167,255),(0,1))]
    shape_corpus=None
    if args.actual_cel_shapes:
        disks=[(args.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
        views=view_inventory(disks)
        cels=[c for v in views['resources'] for loop in v['loops'] for c in loop]
        shapes=sorted({(c['width'],c['height']) for c in cels})
        shape_corpus=dict(views=len(views['resources']),cels=len(cels),unique_shapes=len(shapes),
            max_width=max(w for w,h in shapes),max_height=max(h for w,h in shapes),
            source_disks_sha256=[hashlib.sha256(d).hexdigest() for d in disks])
        assert len(cels)==946 and len(shapes)==178
        cases=[dict(kind='position_valid',x_word=x,y_word=y,width=w,height=h,horizon=36,ignore_horizon=ignore)
            for w,h in shapes
            for x in sorted({0,159-w,160-w,159})
            for y in sorted({-h,1-h,h-2,h-1,h,35,36,37,167,168})
            for ignore in (0,1)]
    expected=capture(prg,cases)
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,
        original_interpreter_sha256=IDENTITY,shape_corpus=shape_corpus,stubbed_helpers=[]),indent=2)+'\n',encoding='utf-8')
    if args.original_only:
        print(json.dumps(dict(original_predicates=len(cases))))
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
    report=dict(result='MISMATCH' if failures else 'PASS',predicate_cases=len(cases),mismatches=len(failures),
        first_divergence=failures[0] if failures else None,original_interpreter_sha256=IDENTITY,shape_corpus=shape_corpus,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,
        limitations=['Pure validity predicate only; no collision/priority/fix-position or full motion qualification',
            'Selected signed16-bit coordinates and byte dimensions/horizons, including arithmetic-wrap boundaries',
            'Out-of-screen/zero-size inputs exercise predicate only, not downstream graphics memory access'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
