#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original timer/PSG execution during a paused VM and native active-bell pause."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import time
from audit_agi_atarist import IDENTITY
from agi_atarist_sound_differential import resources


def capture(prg,data):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE
    from unicorn.m68k_const import (UC_CPU_M68K_M68000, UC_M68K_REG_SR,
        UC_M68K_REG_A7, UC_M68K_REG_PC, UC_M68K_REG_D0)
    text,size=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    u.mem_map(0,0x80000);u.mem_write(0,prg[28:28+text+size])
    u.mem_write(0x20000,data);u.mem_write(0x86ba,struct.pack('>BBIH',30,0,0x20000,len(data)));u.mem_write(0x8704,b'\0\1')
    u.mem_write(0x8c0a,b'\1');u.mem_write(0x9003,bytes([1])*7);u.mem_write(0x911c,b'\1')
    u.mem_write(0x8581,b'\3');u.mem_write(0x8708,b'\3')
    u.mem_write(0x8fee,struct.pack('>II',0x8f9a,0x8f9e))
    u.mem_write(0x8d96,struct.pack('>I',0x40000));u.mem_write(0x40000,bytes.fromhex('aaaa'))
    regs=[0]*16;trace=bytearray();tick=0;phase='start';entered=False;poll=False;main_entries=0
    def hook(cpu,pc,size,unused):
        nonlocal entered,poll,main_entries
        if phase=='pause' and pc==0x2738:entered=True
        if pc==0x37fc:main_entries+=1
        if pc not in (0x3e96,0x4a38):return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        if pc==0x4a38:
            reg,value=struct.unpack('>HH',cpu.mem_read(sp+4,4))
            if reg&128:
                regs[reg&15]=value&255;trace.extend(struct.pack('>IBB',tick,reg&15,value&255))
            else:cpu.reg_write(UC_M68K_REG_D0,regs[reg&15])
        else:
            if entered and phase=='pause' and bytes(cpu.mem_read(sp+4,6))==bytes.fromhex('0001000600ff'):
                poll=True;cpu.emu_stop();return
            cpu.reg_write(UC_M68K_REG_D0,0)
        cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook)
    def call(address,args=b'',stack=0x70000):
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,stack)
        u.mem_write(stack,struct.pack('>I',0x6ff00)+args);u.emu_start(address,0x6ff00,count=100000)
        assert u.reg_read(UC_M68K_REG_PC)==0x6ff00
    call(0x6652,struct.pack('>HH',30,22))
    before=dict(state=u.mem_read(0x91f6,1)[0],completion=u.mem_read(0x8485+22,1)[0])
    assert before==dict(state=1,completion=0)
    phase='pause';u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x6ff00))
    pc=0x2bd4;boundaries=[]
    for _ in range(100):
        poll=False;u.emu_start(pc,0x6ff00,count=100000)
        if u.reg_read(UC_M68K_REG_PC)==0x6ff00:break
        assert poll and entered
        context=u.context_save();sp=u.reg_read(UC_M68K_REG_A7);ret=int.from_bytes(u.mem_read(sp,4),'big')
        # The main CPU context is held at a BIOS read. Execute the real IRQ
        # callback on a disjoint stack,then restore registers only;memory/PSG
        # effects remain,as they do across a hardware interrupt. No reentrant
        # emulation and no original pause/driver/timer helper is replaced.
        tick+=1;phase='irq';call(0x399e,stack=0x65000);phase='pause';u.context_restore(context)
        raw=0x480000 if tick==20 else 0x1c000d if tick==52 else 0
        boundaries.append(dict(tick=tick,state=u.mem_read(0x91f6,1)[0],completion=u.mem_read(0x8485+22,1)[0],raw_key=raw))
        u.reg_write(UC_M68K_REG_D0,raw);u.reg_write(UC_M68K_REG_A7,sp+4);u.reg_write(UC_M68K_REG_PC,ret);pc=ret
    else:raise AssertionError('Original pause exceeded100injected IRQ ticks')
    after=dict(state=u.mem_read(0x91f6,1)[0],completion=u.mem_read(0x8485+22,1)[0],
        keyboard_history=u.mem_read(0x8708,1)[0],input_direction=u.mem_read(0x8581,1)[0],
        clock=int.from_bytes(u.mem_read(0x90d0,4),'big'))
    assert after['state']==0 and after['completion']==1 and after['keyboard_history']==1 and after['input_direction']==3
    assert main_entries==0 and any(row['completion']==1 and row['tick']<52 for row in boundaries)
    return dict(resource=30,before=before,after=after,irq_boundaries=boundaries,trace=trace.hex(),registers=bytes(regs[:14]).hex(),
        vm_main_loop_entries=main_entries,limitations=['Actual original2bd4pause/25b6flush/2738keys/399eIRQ/66fcdriver/3a14silence;no pause/timer/driver stub',
            'GIaccess register-file hardware boundary andBIOS rawkey/text sink supplied;one actualIRQcallback injected at each pausedBIOSpoll',
            'CPU context preserved,IRQ memory effects retained;manual60ms logical ticks,not physical interrupt arrival/cycle timing'])


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','game','artifacts'):ap.add_argument('--'+name,type=Path,required=True)
    for name in ('exe','extra','bell-save','reuse-original','history-original'):ap.add_argument('--'+name,type=Path)
    a=ap.parse_args();prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    if a.reuse_original:
        original=json.loads(a.reuse_original.read_text());assert original['original_interpreter_sha256']==IDENTITY
    else:original=dict(original_interpreter_sha256=IDENTITY,result=capture(prg,resources(a.game)[30]))
    a.artifacts.mkdir(parents=True,exist_ok=False);(a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('PASS original active sound completes while VM paused');return
    assert a.extra and a.bell_save and a.history_original
    history=json.loads(a.history_original.read_text());assert history['original_interpreter_sha256']==IDENTITY
    from test_cli_client import Client
    from test_kq2_atarist import enter_game,key,state,wait_for
    initial=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve(),transcript=a.artifacts/'initialize.jsonl');initial.close()
    shutil.copyfile(a.bell_save,a.artifacts/'run/saves/cli-game.002')
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c);c.command('load',slot=2)
        active=wait_for(c,lambda s:s['room']==5 and s['sound']['playing'] and 5<=s['sound']['generator']['ticks']<=12,seconds=8)
        key(c,27,27);before=state(c);time.sleep(.2);held=state(c)
        assert held['cycles_completed']==before['cycles_completed'] and held['sound']['playing'] and held['v1_variables'][22]==0
        time.sleep(1);key(c,273);arrow=state(c)
        expected=next(row['keyboard_history'] for row in history['rows'] if row['caller']=='page' and row['key_index']==0 and row['previous']==before['st_key_direction'])
        assert arrow['st_key_direction']==expected and arrow['st_input_direction']==before['st_input_direction']
        time.sleep(1.9);completed=state(c)
        assert completed['cycles_completed']==before['cycles_completed'] and not completed['sound']['playing'] and completed['v1_variables'][22]==1
        assert completed['sound']['generator']['timer_ticks']-before['sound']['generator']['timer_ticks']>=45
        key(c,13,13);resumed=wait_for(c,lambda s:s['cycles_completed']>before['cycles_completed'],seconds=2)
        c.close()
    except BaseException:c.abort();raise
    summary=dict(result='PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),bell_save_sha256=hashlib.sha256(a.bell_save.read_bytes()).hexdigest(),
        active=active,before=before,held=held,arrow=arrow,completed_while_paused=completed,resumed=resumed,
        limitations=original['result']['limitations']+['Actual native authored bell saved-state route,no synthetic sound setter;VM cycles held while resource30 finishes and22signals;Enter resumes',
            'Original manualIRQ trace andnative mixer walltime are separate normalized executions;no PCM or exact interrupt phase equality'])
    (a.artifacts/'summary.json').write_text(json.dumps(summary,indent=2)+'\n');print('PASS native active bell completion,clock and ignored-arrow history during pause')


if __name__=='__main__':main()
