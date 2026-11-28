#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute fixed complete VM programs in the original CPU and compiled CE.

No helper stubs. Branch destinations execute, including bounded backward loops
and a signed-word displacement. This is not a general code upload interface.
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


def programs():
    def when(pred, body):
        return bytes([255]+pred+[255])+struct.pack('<h',len(body))+bytes(body)
    loop=when([7,20],[2,20,254,245,255])+bytes([4,30,20,0])
    # Loop displacement: next PC11 -> program0. At most255 decrements.
    assert loop[8:11]==bytes([254,245,255])
    far=bytearray(32776)
    far[:3]=bytes([254,255,127])  # PC3 +32767 ->32770.
    far[8]=0
    far[32770:]=bytes([3,30,70,254,0,128])  # PC32776 -32768 ->8.
    return [
        bytes([4,30,20,1,30,2,30,5,30,255,7,30,1,0]),
        when([1,20,0],[3,30,111])+bytes([5,30,1,0]),
        loop,
        when([252,1,20,0,253,2,20,21,252],when([3,21,250],[3,30,222]))+bytes([1,31,0]),
        bytes([254,3,0,3,30,99,3,31,252,0]),
        bytes([3,30,17,0,3,30,99,0]),
        bytes([82,3,30,42,82,1,30,0]),
        bytes(far),
        bytes([3,252,3,4,30,252,0]),
        bytes([3,250,0,4,30,250,0]),
        bytes([3,254,1,4,30,254,0]),
        bytes([4,250,20,4,30,250,0]),
        bytes([4,252,20,4,30,252,0]),
        bytes([4,254,20,4,30,254,0]),
    ]


def capture(prg,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    cpu=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);cpu.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    cpu.mem_map(0,0x100000);cpu.mem_write(0,prg[28:28+text+data])
    output=[]
    for case in cases:
        code=programs()[case['resource']]
        variables=bytearray(256);variables[20:22]=bytes([case['value'],case['value2']])
        variables[250]=1;variables[252]=7
        cpu.mem_write(0x8485,bytes(variables));cpu.mem_write(0x7b35,b'\1')
        cpu.mem_write(0x18000,code);cpu.mem_write(0x909a,struct.pack('>I',0x18000))
        cpu.mem_write(0x30000,struct.pack('>I',0x2ff00))
        cpu.reg_write(UC_M68K_REG_SR,0x2000);cpu.reg_write(UC_M68K_REG_A7,0x30000)
        cpu.emu_start(0x564c,0x2ff00,count=200000)
        assert cpu.reg_read(UC_M68K_REG_PC)==0x2ff00,case
        output.append(dict(variables=bytes(cpu.mem_read(0x8485,256)).hex(),
                           ip=cpu.reg_read(UC_M68K_REG_D0)-0x18000,
                           input_direction=cpu.mem_read(0x8581,1)[0],
                           player_control=bool(cpu.mem_read(0x857f,1)[0]),
                           block_active=bool(cpu.mem_read(0x8583,1)[0])))
    return output


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','artifacts'): ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','game','reuse-original'):ap.add_argument('--'+n,type=Path)
    ap.add_argument('--original-only',action='store_true')
    args=ap.parse_args();args.artifacts.mkdir(parents=True,exist_ok=False)
    prg=args.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    values=(0,1,2,127,249,250,251,252,253,254,255)
    cases=[dict(kind='vm_program',resource=p,value=a,value2=b) for p,a,b in itertools.product(range(len(programs())),values,values)]
    provenance=dict(original_interpreter_sha256=IDENTITY,program_sha256=[hashlib.sha256(p).hexdigest() for p in programs()],stubbed_helpers=[])
    if args.reuse_original:
        saved=json.loads(args.reuse_original.read_text());assert saved['cases']==cases
        assert all(saved[k]==v for k,v in provenance.items());expected=saved['results']
    else:expected=capture(prg,cases)
    (args.artifacts/'original.json').write_text(json.dumps(dict(cases=cases,results=expected,**provenance),indent=2)+'\n')
    if args.original_only:print('Original programs',len(cases));return
    assert args.exe and args.extra and args.game
    client=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve());actual=[]
    try:
        client.launch(args.game.resolve(),'atari','kq2','agi');enter_game(client)
        for i in range(0,len(cases),32):actual.extend(client.command('agi_fixtures',cases=cases[i:i+32])['results'])
        client.close()
    except BaseException:client.abort();raise
    assert len(actual)==len(expected)==len(cases)
    comparisons=[dict(input=c,original=w,ce={k:g[k] for k in w},equal=all(g[k]==v for k,v in w.items())) for c,w,g in zip(cases,expected,actual)]
    failures=[c for c in comparisons if not c['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',cases=len(cases),mismatches=len(failures),first_divergence=failures[:1],comparisons=comparisons,ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),**provenance,limitations=['Fourteen fixed complete programs; branch bodies/return and bounded loops execute; no resource loading or scheduler in this suite','Raw variables and direction/player/block aliases compared; other high aliases and physical input remain separate'])
    (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(cases),len(failures))
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
