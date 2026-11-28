#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare collision predicates for two registered objects on original and CE.

Original active-list construction is not stubbed: it is not called. The two
objects are pre-registered explicitly. List lifecycle remains a separate contract.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

# Subject x/y/previous-y=100/100/100, width10 except previous-y in crossing cases.
# Each entry: subject previous-y, other x/y/previous-y; both widths10.
GEOMETRIES=((100,105,100,100),(100,111,100,100),(100,110,100,100),
            (100,90,100,100),(98,105,99,100),(102,105,101,100),
            (100,105,99,100),(100,105,101,100))


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x40000)
    u.mem_write(0,prg[28:28+text+data])
    u.mem_write(0x919a,struct.pack('>I',0x26000))
    u.mem_write(0x86fc,struct.pack('>H',2))
    u.mem_write(0x8712,struct.pack('>II',0x26000,0x26042))
    results=[]
    for case in cases:
        previous,other_x,other_y,other_previous=GEOMETRIES[case['value']]
        objects=[]
        for n in range(2):
            obj=bytearray(66)
            struct.pack_into('>HHH',obj,2,0 if not n or case['value2'] else 1,
                100 if not n else other_x,100 if not n else other_y)
            struct.pack_into('>h',obj,0x28,previous if not n else other_previous)
            struct.pack_into('>H',obj,0x2a,10)
            bits=case['flags'] if not n else case['drawn']
            flags=(1 if bits&1 else 0)|(64 if bits&2 else 0)|(512 if bits&4 else 0)
            struct.pack_into('>H',obj,0x3c,flags)
            objects.append(bytes(obj))
            u.mem_write(0x26000+n*66,bytes(obj))
        if case.get('old_count',0):
            # Execute actual original stop.motion on object1 through dispatch.
            u.mem_write(0x28000,bytes([0x28,1,0]))
            u.reg_write(UC_M68K_REG_SR,0x2000)
            u.reg_write(UC_M68K_REG_A7,0x30000)
            u.mem_write(0x30000,struct.pack('>II',0x2ff00,0x28000))
            u.emu_start(0x4c,0x2ff00,count=10000)
            assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
            expected=bytearray(objects[1])
            flags=struct.unpack_from('>H',expected,0x3c)[0]&~64
            struct.pack_into('>H',expected,0x3c,flags)
            assert bytes(u.mem_read(0x26042,66))==expected
            assert bytes(u.mem_read(0x86fc,2))==struct.pack('>H',2)
            assert bytes(u.mem_read(0x8712,8))==struct.pack('>II',0x26000,0x26042)
            objects[1]=bytes(expected)
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x30000)
        u.mem_write(0x30000,struct.pack('>II',0x2ff00,0x26000))
        u.emu_start(0x1d62,0x2ff00,count=1000)
        assert u.reg_read(UC_M68K_REG_PC)==0x2ff00
        result=u.reg_read(UC_M68K_REG_D0)&65535
        assert result in (0,1)
        assert bytes(u.mem_read(0x26000,132))==b''.join(objects)
        results.append(dict(collision=bool(result),objects_unchanged=True,other_flags=struct.unpack_from('>H',objects[1],0x3c)[0]))
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--stop-motion',action='store_true')
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='collision',value=g,flags=a,drawn=b,value2=same,old_count=int(args.stop_motion))
        for g,a,b,same in itertools.product(range(8),range(8),range(8),range(2))]
    expected=capture(prg,cases)
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,
        original_interpreter_sha256=IDENTITY,stubbed_helpers=[],registered_objects=2),indent=2)+'\n',encoding='utf-8')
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
        first_divergence=failures[0] if failures else None,original_interpreter_sha256=IDENTITY,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,
        limitations=['Two explicitly registered original objects; stop.motion optionally executed through dispatch and list retention asserted; list-building/other lifecycle separate',
            'Eight fixed contact/crossing geometries, all drawn/animated/ignore combinations, equal/distinct IDs',
            'No priority, relocation search, full motion, unregistered drawn-object or signed-overflow qualification'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
