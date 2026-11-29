#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original console-page and object-footer acknowledgement key classes."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY


def capture(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0, UC_M68K_REG_D7)
    text,data=struct.unpack_from('>II',prg,2)
    cases=[('enter',[],0x1c000d),('escape',[],0x1001b),('equals',[],0x0d003d),
        ('space',[0x390020],0x1c000d),('letter',[0x1e0061],0x1c000d),('arrow',[0x480000],0x1c000d),
        ('F1',[0x3b0000],0x1c000d),('Tab',[0x0f0009],0x1c000d),
        ('CtrlS',[0x1f0013],0x1c000d),('CtrlP',[0x190010],0x1c000d)]
    rows=[]
    for caller in ('page','viewer-footer'):
        for name,ignored,resume in cases:
            u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
            u.mem_map(0,0x40000);u.mem_write(0,prg[28:28+text+data])
            u.mem_write(0x8fee,struct.pack('>II',0x8f9a,0x8f9e));u.mem_write(0x7b40,bytes([4,1]))
            pending=[];reads=[];accepted=[];filter_calls=[];armed=False
            sequence=[part for value in ignored+[resume] for part in (value,0)]
            if caller=='page':pending[:]=sequence;armed=True
            def hook(cpu,pc,size,unused):
                nonlocal armed
                if pc==0x27aa and caller=='viewer-footer' and not armed:
                    pending[:]=sequence;armed=True
                if pc==0x276c:filter_calls.append(True)
                if pc==0x2786:accepted.append(cpu.reg_read(UC_M68K_REG_D7)&65535)
                if pc!=0x3e96:return
                sp=cpu.reg_read(UC_M68K_REG_A7);value=0
                if bytes(cpu.mem_read(sp+4,6))==bytes.fromhex('0001000600ff'):
                    value=pending.pop(0) if pending else 0;reads.append(value)
                cpu.reg_write(UC_M68K_REG_D0,value);cpu.reg_write(UC_M68K_REG_A7,sp+4)
                cpu.reg_write(UC_M68K_REG_PC,int.from_bytes(cpu.mem_read(sp,4),'big'))
            u.hook_add(UC_HOOK_CODE,hook);u.reg_write(UC_M68K_REG_SR,0x2000)
            u.reg_write(UC_M68K_REG_A7,0x30000);u.mem_write(0x30000,struct.pack('>I',0x2ff00))
            u.emu_start(0x5816 if caller=='page' else 0x2798,0x2ff00,count=100000)
            assert u.reg_read(UC_M68K_REG_PC)==0x2ff00 and armed
            want=27 if name=='escape' else 13
            assert accepted==[want],(caller,name,accepted)
            assert len(filter_calls)>=len(ignored)+1
            rows.append(dict(caller=caller,name=name,ignored_raw=ignored,resume_raw=resume,accepted=accepted,
                filter_calls=len(filter_calls),bios_reads=reads,page_line_count=u.mem_read(0x7b40,1)[0],
                keyboard_history=u.mem_read(0x8708,1)[0],input_direction=u.mem_read(0x8581,1)[0]))
    return rows


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    a=ap.parse_args();prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    rows=capture(prg);a.artifacts.mkdir(parents=True,exist_ok=False)
    report=dict(result='PASS',original_interpreter_sha256=IDENTITY,rows=rows,
        limitations=['Actual5816 console-page and2798 viewer-footer waits,275e/276c filter,26ea/25dc queue/3660 translation execute',
            'Only3e96 BIOS text sink/raw-key source supplied;page initialized4lines andno playing sound91f6=0',
            'Viewer keys arrive after actual25b6 input flush;page preserves incoming queue;no physical raster/timer/sound-duration claim'])
    (a.artifacts/'original.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS original text acknowledgement cases',len(rows))


if __name__=='__main__':main()
