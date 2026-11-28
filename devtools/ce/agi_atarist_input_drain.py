#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Enabled/disabled input service with fixed queued raw keyboard sequences."""
import argparse,hashlib,itertools,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
from agi_atarist_have_key_differential import relocated_image
from test_cli_client import Client
from test_kq2_atarist import enter_game
RAW_SEQUENCES=((),(0x480000,),(0x480000,0x4d0000),(0x3e0000,0x400000),(0x480000,0x420000,0x500000),(0x480000,0x480000),(0x420000,0x420000),(0x3e0000,0x4d0000,0x400000,0x500000))

def capture(prg,cases,base=0):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_D0,UC_M68K_REG_PC
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x80000)
    image=relocated_image(prg,base);pending=[];bios=[]
    def hook(cpu,address,size,unused):
        if address!=base+0x3e96:return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        function=bytes(cpu.mem_read(sp+4,6));assert function==bytes.fromhex('0001000600ff'),function.hex()
        value=pending.pop(0) if pending else 0;bios.append(value)
        cpu.reg_write(UC_M68K_REG_D0,value);cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook);results=[]
    for case in cases:
        u.mem_write(base,image);u.mem_write(base+len(image),bytes(0x9400-len(image)))
        u.mem_write(base+0x8c6c,bytes([case['flags']]));u.mem_write(base+0x8581,bytes([case['value']]))
        u.mem_write(base+0x8708,bytes([case['value2']]));u.mem_write(base+0x8582,bytes(1))
        u.mem_write(base+0x8fee,struct.pack('>II',base+0x8f9a,base+0x8f9e))
        u.mem_write(base+0x919a,struct.pack('>I',0x50000));obj=bytearray(66)
        struct.pack_into('>HH',obj,0x34,case['old_count'],0);u.mem_write(0x50000,bytes(obj))
        u.mem_write(base+0x857f,bytes([case['ego']]))
        pending[:]=list(RAW_SEQUENCES[case['resource']]);bios.clear()
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x6ff00))
        u.emu_start(base+0x69de,0x6ff00,count=100000);assert u.reg_read(UC_M68K_REG_PC)==0x6ff00,case
        assert bytes(u.mem_read(0x50000,66))==obj
        results.append(dict(input_direction=u.mem_read(base+0x8581,1)[0],key_direction=u.mem_read(base+0x8708,1)[0],controllers=list(u.mem_read(base+0x910c,20)),remaining=len(pending)))
    return results

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','game','extra','reuse_original'):ap.add_argument('--'+n.replace('_','-'),type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);p=a.interpreter.read_bytes();assert hashlib.sha256(p).hexdigest()==IDENTITY
    cases=[dict(kind='input_drain',resource=seq,value=latch,value2=previous,flags=enabled,ego=control,old_count=3) for seq,latch,previous,enabled,control in itertools.product(range(8),(0,7),(0,3,7),(0,1),(0,1))]
    if a.reuse_original:
        original=json.loads(a.reuse_original.read_text());assert original['original_interpreter_sha256']==IDENTITY and original['cases']==cases
    else:
        expected=capture(p,cases);assert capture(p,cases,0x1b018)==expected
        original=dict(original_interpreter_sha256=IDENTITY,cases=cases,results=expected,limitations=['Actual original69de enabled service,25dc queue,3660 keyboard translation,2bd4 controller dispatch; onlyTOS console BIOS3e96 supplies fixed keys','No text/edit/Enter or built-in controller13..19 actions; native logical keys correspond to actual original raw scans','Two direction latches,20 controller flags and pending-event count at one service boundary; no physical cadence/joystick claim'])
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original input service',len(cases));return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());actual=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for at in range(0,len(cases),64):actual.extend(c.command('agi_fixtures',cases=cases[at:at+64])['results'])
        c.close()
    except BaseException:c.abort();raise
    rows=[dict(input=case,original=want,ce={k:got[k] for k in want},equal=all(got[k]==v for k,v in want.items())) for case,want,got in zip(cases,original['results'],actual)]
    failures=[x for x in rows if not x['equal']];report=dict(result='MISMATCH' if failures else 'PASS',cases=len(cases),mismatches=len(failures),comparisons=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=original['limitations'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(cases),len(failures));print(failures[:1])
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
