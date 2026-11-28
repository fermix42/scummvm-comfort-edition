#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original priority/water/trigger predicate with compiled CE.

Original initialization1bec and predicate1c10 execute without helper stubs.
Fixtures use consistent cel width/object size and default priority bands.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY,view_inventory
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x80000)
    u.mem_write(0,prg[28:28+text+data])
    u.mem_write(0x9030,struct.pack('>I',0x50000))
    u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
    def call(address,arg=None):
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x70000)
        u.mem_write(0x70000,struct.pack('>II',0x6ff00,arg or 0))
        u.emu_start(address,0x6ff00,count=10000)
        assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
    call(0x1bec)
    bands=bytes(u.mem_read(0x8eea,168)).hex()
    results=[]
    for case in cases:
        obj=bytearray(66)
        struct.pack_into('>HHH',obj,2,0 if case['ego'] else 1,8,case['y'])
        struct.pack_into('>I',obj,0x1a,0x20000)
        struct.pack_into('>HH',obj,0x2a,case['width'],1)
        initial=12 if case['resource']==0 else 4 if case['resource']==1 else 15
        struct.pack_into('>H',obj,0x3a,initial)
        bits=case['flags']
        flags=(2 if bits&1 else 0)|(256 if bits&2 else 0)|(2048 if bits&4 else 0)|(4 if case['resource'] else 0)
        struct.pack_into('>H',obj,0x3c,flags)
        u.mem_write(0x26000,bytes(obj))
        u.mem_write(0x20000,bytes([case['width']]))
        values=(case['value'],case['value2'],case['old_count'])
        pixels=bytes([values[0]]*case['width']) if case['stationary'] else bytes(values)
        u.mem_write(0x50000+160*case['y']+8,pixels)
        u.mem_write(0x8489,bytes([17]))
        u.mem_write(0x848f,bytes([23]))
        call(0x1c10,0x26000)
        valid=u.reg_read(UC_M68K_REG_D0)&255
        assert valid in (0,1)
        priority=struct.unpack('>H',u.mem_read(0x2603a,2))[0]
        struct.pack_into('>H',obj,0x3a,priority)
        assert bytes(u.mem_read(0x26000,66))==obj
        assert bytes(u.mem_read(0x50000+160*case['y']+8,len(pixels)))==pixels
        results.append(dict(valid=bool(valid),priority=priority,water=u.mem_read(0x8489,1)[0],
            trigger=u.mem_read(0x848f,1)[0],object_unchanged_except_priority=True))
    return results,bands


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    colors=(0,1,2,3,4,15)
    cases=[dict(kind='priority_check',value=a,value2=b,old_count=c,flags=f,resource=mode,ego=ego,
        y=100,width=3,stationary=0)
        for a,b,c,f,mode,ego in itertools.product(colors,colors,colors,range(8),(1,2),range(2))]
    cases += [dict(kind='priority_check',value=4,value2=4,old_count=4,flags=0,resource=0,ego=ego,
        y=y,width=3,stationary=0) for y,ego in itertools.product(range(168),range(2))]
    disks=[(args.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
    views=view_inventory(disks)
    cels=[c for v in views['resources'] for loop in v['loops'] for c in loop]
    widths=sorted({c['width'] for c in cels})
    assert len(cels)==946 and all(1<=w<=49 for w in widths)
    cases += [dict(kind='priority_check',value=color,value2=0,old_count=0,flags=f,resource=mode,
        ego=ego,y=100,width=w,stationary=1)
        for w,color,f,mode,ego in itertools.product(widths,colors,range(8),(1,2),range(2))]
    expected,bands=capture(prg,cases)
    provenance=dict(original_interpreter_sha256=IDENTITY,stubbed_helpers=[],actual_cel_widths=widths,
        actual_cels=len(cels),source_disks_sha256=[hashlib.sha256(d).hexdigest() for d in disks])
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,
        default_bands_hex=bands,**provenance),indent=2)+'\n',encoding='utf-8')
    if args.original_only:
        print(json.dumps(dict(original_predicates=len(cases),actual_widths=len(widths))))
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
        first_divergence=failures[0] if failures else None,**provenance,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,
        limitations=['Consistent original cel width/CE xSize; three-pixel mixed patterns and uniform actual-width spans',
            'Default bands only; all168 baseline rows checked, ego/non-ego state and fixed priority4/15',
            'No full movement, collision, relocation, malformed width0 or custom-band lifecycle qualification'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
