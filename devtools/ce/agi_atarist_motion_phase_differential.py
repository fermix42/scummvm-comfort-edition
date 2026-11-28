#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare actual original registration/pre-motion phase with compiled CE.

Original1516 and actual animate.obj dispatch execute. Allocation-size22f8 and
allocator3c82 return private buffers; position/graphics phase3ec0 is skipped.
Cycling is disabled. This qualifies pre-motion scheduling, not scene publication.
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

SEQUENCES=((0,1,2),(0,2,1),(0,1,2,1),(0,2,1,2))


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    image=prg[28:28+text+data]
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x80000)
    draws=allocations=0
    def hook(cpu,address,size,context):
        nonlocal draws,allocations
        if address==0x4daa:
            draws+=1
        if address not in (0x22f8,0x3c82,0x3ec0):
            return
        sp=cpu.reg_read(UC_M68K_REG_A7)
        ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        if address==0x22f8:
            cpu.reg_write(UC_M68K_REG_D0,32)
        elif address==0x3c82:
            cpu.reg_write(UC_M68K_REG_D0,0x60000+allocations*256)
            allocations+=1
        else:
            cpu.reg_write(UC_M68K_REG_D0,0)
        cpu.reg_write(UC_M68K_REG_A7,sp+4)
        cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook)
    def call(address,arg=0):
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0x70000)
        u.mem_write(0x70000,struct.pack('>II',0x6ff00,arg))
        u.emu_start(address,0x6ff00,count=100000)
        assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
    results=[]
    for case in cases:
        u.mem_write(0,image)
        u.mem_write(text+data,bytes(0x9400-text-data))
        u.mem_write(0x919a,struct.pack('>I',0x26000))
        u.mem_write(0x91ee,struct.pack('>H',2))
        u.mem_write(0x86fc,bytes(2))
        u.mem_write(0x8712,bytes(20))
        for n in range(3):
            obj=bytearray(66)
            struct.pack_into('>H',obj,2,n)
            u.mem_write(0x26000+66*n,bytes(obj))
        sequence=SEQUENCES[case['resource']]
        program=b''.join(bytes([10,n]) for n in sequence)+bytes(1)
        u.mem_write(0x28000,program)
        allocations=0
        call(0x4c,0x28000)
        assert allocations==len(sequence)
        assert struct.unpack('>H',u.mem_read(0x86fc,2))[0]==len(sequence)
        registered=struct.unpack('>'+str(len(sequence))+'I',u.mem_read(0x8712,4*len(sequence)))
        assert registered==tuple(0x26000+66*n for n in sequence)
        assert bytes(u.mem_read(0x8712+4*len(sequence),4))==bytes(4)
        for n in range(3):
            obj=bytearray(u.mem_read(0x26000+66*n,66))
            if not n:
                struct.pack_into('>H',obj,0x3c,0)
            else:
                x=30 if n==1 else 100
                struct.pack_into('>HH',obj,4,x,100)
                struct.pack_into('>HH',obj,0x26,x if case['stationary'] else x-1,100)
                struct.pack_into('>HHH',obj,0x2a,6,32,1)
                struct.pack_into('>HHH',obj,0x34,3,1,0)
                flags=0x11|(0x40 if case['value']&(1<<(n-1)) else 0)
                struct.pack_into('>H',obj,0x3c,flags)
                obj[0x3e]=case['old_count']
            u.mem_write(0x26000+66*n,bytes(obj))
        u.mem_write(0x8583,bytes(1))
        u.mem_write(0x9048,struct.pack('>H',case['seed']))
        draws=0
        call(0x1516)
        objects=[]
        for n in (1,2):
            obj=bytes(u.mem_read(0x26000+66*n,66))
            objects.append(dict(id=n,direction=struct.unpack_from('>H',obj,0x34)[0],
                count=obj[0x3e],flags=struct.unpack_from('>H',obj,0x3c)[0]))
        results.append(dict(objects=objects,seed=struct.unpack('>H',u.mem_read(0x9048,2))[0],draws=draws))
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):
        ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--ascending-only',action='store_true')
    ap.add_argument('--host-step-counts',action='store_true')
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='rng_motion_phase',seed=seed,resource=seq,value=flags,old_count=count,stationary=stationary)
        for seed,seq,flags,count,stationary in itertools.product(
            (0,1,2,0x1234,0x7fff,0x8000,0xbeef,0xffff),range(4),range(4),(0,7,255),range(2))]
    if args.ascending_only:
        cases=[c for c in cases if c['resource']==0]
    if args.host_step_counts:
        cases=[dict(c,step_count=n) for c in cases for n in (0,1,2)]
    expected=capture(prg,cases)
    provenance=dict(original_interpreter_sha256=IDENTITY,
        stubbed_helpers=['22f8 background-size32','3c82 private allocation buffers','3ec0 position/graphics phase skipped'])
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,**provenance),indent=2)+'\n',encoding='utf-8')
    if args.original_only:
        print(json.dumps(dict(original_phase_cases=len(cases))))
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
    subsets=[dict(sequence=n,cases=sum(c['input']['resource']==n for c in comparisons),
        mismatches=sum(c['input']['resource']==n and not c['equal'] for c in comparisons)) for n in range(4)]
    report=dict(subsets=subsets,result='MISMATCH' if failures else 'PASS',phase_cases=len(cases),mismatches=len(failures),
        first_divergence=failures[0] if failures else None,**provenance,
        ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,
        limitations=['Pre-motion AI only; position/graphics publication3ec0 stubbed and cycling disabled',
            'Two wandering NPCs, fixed geometry, inactive block and four registration sequences; host-only step count varied when requested',
            'Allocation helpers stubbed; no allocator, full registered-list lifetime or persistence qualification'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='comparisons'}))
    if failures:
        raise SystemExit(1)

if __name__=='__main__':
    main()
