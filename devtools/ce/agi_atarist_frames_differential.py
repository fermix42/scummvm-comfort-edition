#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare complete original1516 motion/animation/position/rendering frames.

Synthetic view/planes are generated independently; no game scripts or resources
are changed. Original graphics dispatch selects its real16-color helpers, as the
platform setup does. No original routine is replaced by a stub.
"""
import argparse
from functools import lru_cache
import hashlib
import itertools
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

SEQUENCES=((0,1,2),(0,2,1),(0,1,2,1),(0,2,1,2))


def view_bytes():
    # Four loops, three2x2 cels each; no transparency in their colored pixels.
    data=bytearray([1,1,4,0,0]+[0]*8)
    for loop in range(4):
        struct.pack_into('<H',data,5+2*loop,len(data))
        at=len(data)
        data.extend([3]+[0]*6)
        for cel in range(3):
            struct.pack_into('<H',data,at+1+2*cel,len(data)-at)
            color=5+loop+cel
            data.extend([2,2,0,(color<<4)|2,0,(color<<4)|2,0])
    return bytes(data)


@lru_cache(maxsize=8192)
def colors(words):
    return bytes(sum(((w>>(15-2*n))&1)<<p for p,w in enumerate(words)) for n in range(8))


def fnv(data):
    h=2166136261
    for b in data: h=((h^b)*16777619)&0xffffffff
    return h


def rle(data):
    return ''.join(f'{sum(1 for _ in group):04x}{value:02x}' for value,group in itertools.groupby(data))


def logical(u,base):
    raw=bytes(u.mem_read(base,26880))
    return b''.join(colors(w) for w in struct.iter_unpack('>4H',raw))


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC
    text,data=struct.unpack_from('>II',prg,2)
    image=prg[28:28+text+data]
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN)
    u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x100000)
    draws=0
    def hook(cpu,address,size,context):
        nonlocal draws
        if address==0x4daa: draws+=1
    u.hook_add(UC_HOOK_CODE,hook)
    def call(address,args=b''):
        u.reg_write(UC_M68K_REG_SR,0x2000)
        u.reg_write(UC_M68K_REG_A7,0xf0000)
        u.mem_write(0xf0000,struct.pack('>I',0xeff00)+args)
        u.emu_start(address,0xeff00,count=2000000)
        assert u.reg_read(UC_M68K_REG_PC)==0xeff00,(hex(address),case)
    results=[]
    for case in cases:
        u.mem_write(0,image)
        u.mem_write(text+data,bytes(0x9400-text-data))
        # Select original16-color save/restore/publish/blit dispatch targets.
        for vector,target in ((0x33c0,0x7404),(0x33c6,0x748c),(0x33cc,0x74d8),(0x33d2,0x758c)):
            assert bytes(u.mem_read(vector,2))==bytes.fromhex('4ef9')
            u.mem_write(vector+2,struct.pack('>I',target))
        u.mem_write(0x902c,struct.pack('>III',0x40000,0x50000,0x50000+26880))
        u.mem_write(0x842a,struct.pack('>I',0x70000))
        u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
        u.mem_write(0x919a,struct.pack('>I',0x26000))
        u.mem_write(0x8706,struct.pack('>H',36))
        u.mem_write(0x8485,bytes(256))
        u.mem_write(0x8583,bytes(1))
        call(0x1bec)
        u.mem_write(0x20000,view_bytes())
        for n in range(3):
            ptr=0x26000+66*n
            obj=bytearray(66)
            struct.pack_into('>HHHH',obj,0,4,n,80 if n==0 else 30 if n==1 else 34 if case['flags'] else 100,100)
            u.mem_write(ptr,bytes(obj))
            u.mem_write(0x8732+254*4,struct.pack('>I',0x20000))
            call(0x6cb0,struct.pack('>IH',ptr,254))
            obj=bytearray(u.mem_read(ptr,66))
            x=struct.unpack_from('>H',obj,4)[0]
            struct.pack_into('>I',obj,0x1e,struct.unpack_from('>I',obj,0x1a)[0])
            struct.pack_into('>I',obj,0x22,0x60000+n*4096)
            struct.pack_into('>HH',obj,0x26,x,100)
            struct.pack_into('>HHHHHHH',obj,0x2e,1,1,case['old_count'],3 if n==1 else 7,case['value'] if n else 0,0 if case['value2']<2 else case['value2']-1,4)
            flags=0 if not n else 0x55|(0x20 if case['value2'] else 0)
            struct.pack_into('>H',obj,0x3c,flags)
            if case['value']==2: obj[0x3e:0x42]=bytes([2,40+n,255,0])
            elif case['value']==3: obj[0x3e:0x42]=bytes([x+4,100,1,40+n])
            else: obj[0x3e:0x42]=bytes([3,0,0,0])
            u.mem_write(ptr,bytes(obj))
        seq=SEQUENCES[case['resource']]
        u.mem_write(0x86fc,struct.pack('>H',len(seq)))
        u.mem_write(0x8712,struct.pack('>'+str(len(seq)+1)+'I',*(0x26000+66*n for n in seq),0))
        u.mem_write(0x90ce,bytes(2))
        u.mem_write(0x40000,bytes(26880));u.mem_write(0x50000,bytes([4])*26880);u.mem_write(0x70000,bytes(26880))
        call(0x1376)
        u.mem_write(0x9048,struct.pack('>H',case['seed']));draws=0
        frames=[]
        for frame in range(8):
            call(0x1516)
            objects=[]
            for n in range(3):
                obj=bytes(u.mem_read(0x26000+66*n,66))
                word=lambda off:struct.unpack_from('>H',obj,off)[0]
                signed=lambda off:struct.unpack_from('>h',obj,off)[0]
                objects.append(dict(id=n,x=signed(4),y=signed(6),previous_x=signed(0x26),previous_y=signed(0x28),
                    direction=word(0x34),motion=word(0x36),cycle=word(0x38),cel=word(0x16),loop=word(0xe),
                    cycle_count=word(0x32),flags=word(0x3c)&0x3fff,priority=word(0x3a),
                    count=obj[0x3e] if case['value']==1 else obj[0x40] if case['value']==2 else 0))
            visual=logical(u,0x40000);priority=bytes(u.mem_read(0x50000,26880))
            frames.append(dict(objects=objects,seed=struct.unpack('>H',u.mem_read(0x9048,2))[0],draws=draws,
                variables=bytes(u.mem_read(0x8485,64)).hex(),visual=fnv(visual),priority=fnv(priority),visual_rle=rle(visual),priority_rle=rle(priority)))
        results.append(dict(trace=frames))
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('extra','game','interpreter','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    ap.add_argument('--exe',type=Path)
    ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--reuse-original',type=Path)
    args=ap.parse_args();args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='movement_frames',seed=seed,resource=seq,value=mode,value2=cycle,old_count=count,flags=close)
        for seed,seq,mode,cycle,count,close in itertools.product((0x1234,),range(4),range(4),range(4),(1,2),range(2))]
    if args.reuse_original:
        saved=json.loads(args.reuse_original.read_text())
        assert saved['original_interpreter_sha256']==IDENTITY and saved['cases']==cases and saved['trace_schema']==2
        assert not any((args.reuse_original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
        expected=saved['results']
    else:
        expected=capture(prg,cases)
    provenance=dict(trace_schema=2,original_interpreter_sha256=IDENTITY,stubbed_helpers=[],original_frame='1516 through3ec0/12f6/1376 and actual16-color graphics helpers',synthetic_view_sha256=hashlib.sha256(view_bytes()).hexdigest())
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,**provenance),indent=2)+'\n')
    if args.original_only: print(json.dumps(dict(original_cases=len(cases),frames=len(cases)*8)));return
    assert args.exe
    c=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve());actual=[]
    try:
        c.launch(args.game.resolve(),'atari','kq2','agi');enter_game(c)
        for start in range(0,len(cases),8):actual.extend(c.command('agi_fixtures',cases=cases[start:start+8])['results'])
        c.close()
    except BaseException:c.abort();raise
    assert len(actual)==len(expected)==len(cases)
    comparisons=[dict(input=case,original=want,ce={k:got[k] for k in want},equal=all(got[k]==v for k,v in want.items())) for case,want,got in zip(cases,expected,actual)]
    failures=[x for x in comparisons if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',cases=len(cases),frames=len(cases)*8,mismatches=len(failures),first_divergence=failures[0] if failures else None,**provenance,ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),comparisons=comparisons,limitations=['Fixed synthetic4-loop3-cel2x2 views; eight complete frames; no script scheduler/input/room/save integration in this suite'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('comparisons','first_divergence')}))
    if failures: print(json.dumps(failures[0])[:2500]);raise SystemExit(1)

if __name__=='__main__': main()
