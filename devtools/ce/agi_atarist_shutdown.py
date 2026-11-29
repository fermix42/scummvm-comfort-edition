#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original command41 to TOS termination and authored native quit flow."""
import argparse,hashlib,json,struct,time
from pathlib import Path
from agi_atarist_vm_readback import machine,call
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game,say,key,wait_for,state


def original(prg,active):
    from unicorn import UC_HOOK_CODE
    from unicorn.m68k_const import UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    u=machine(prg);calls=[];terminated=False;irq=False
    u.mem_write(0x91f6,bytes([int(active)]));u.mem_write(0x9086,b'\x16');u.mem_write(0x8485+22,b'\0')
    u.mem_write(0x9003,bytes([1])*7);u.mem_write(0x8fee,struct.pack('>II',0x8f9a,0x8f9e))
    def hook(cpu,pc,size,unused):
        nonlocal terminated,irq
        if pc==0x3a64 and cpu.mem_read(0x91f6,1)[0]==2:irq=True;cpu.emu_stop();return
        if pc not in (0x3e96,0x4a38):return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret=int.from_bytes(cpu.mem_read(sp,4),'big')
        if pc==0x3e96:
            words=struct.unpack('>HH',cpu.mem_read(sp+4,4));calls.append(words)
            if words==(1,0x4c):terminated=True;cpu.emu_stop();return
        cpu.reg_write(UC_M68K_REG_D0,0);cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook);u.mem_write(0x18000,b'\x41\0')
    u.mem_write(0x70000,struct.pack('>II',0x7ff00,0x18000));u.reg_write(UC_M68K_REG_A7,0x70000)
    pc=0x4c;ticks=0
    for _ in range(3):
        irq=False;u.emu_start(pc,0x7ff00,count=200000)
        if terminated:break
        assert irq
        context=u.context_save();pc=u.reg_read(UC_M68K_REG_PC)
        # Real sound callback services the pending stop on a disjoint stack.
        u.reg_write(UC_M68K_REG_A7,0x60000);u.mem_write(0x60000,struct.pack('>I',0x5ff00))
        u.emu_start(0x3a14,0x5ff00,count=100000);assert u.reg_read(UC_M68K_REG_PC)==0x5ff00
        ticks+=1;u.context_restore(context)
    assert terminated and u.mem_read(0x91f6,1)[0]==0
    completion=u.mem_read(0x8485+22,1)[0];assert completion==int(active)
    return dict(active=active,terminated=True,sound_state=0,completion=completion,sound_service_calls=ticks,tos_calls=calls)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','reuse-original'):p.add_argument('--'+n,type=Path)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    o=json.loads(a.reuse_original.read_text()) if a.reuse_original else dict(original_interpreter_sha256=IDENTITY,cases=[original(prg,b) for b in (False,True)])
    assert o['original_interpreter_sha256']==IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(o,indent=2)+'\n')
    if not a.exe:print('Original shutdown2PASS');return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        say(c,'fast talk');c.command('advance',frames=2);key(c,275)
        wait_for(c,lambda s:s['room']==2 and s['inner_loop']==-1,seconds=20);key(c,275);c.command('advance',frames=2)
        assert 99 in state(c)['v1_logics'];say(c,'quit')
        deadline=time.monotonic()+10;observations=[]
        while time.monotonic()<deadline:
            try:response=c.command('status')
            except EOFError:
                assert c.process.wait(timeout=10)==0
                observations.append(dict(process_exit=0));break
            observations.append(response)
            if response.get('status')=='idle':break
            time.sleep(.05)
        else:raise AssertionError(observations[-1])
        c.close()
    except BaseException:c.abort();raise
    report=dict(result='PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),observations=observations,limitations=['Original actual command41/3a54/6770/699c;BIOS/XBIOS/GEMDOS and GIaccess hardware supplied;active pending stop serviced by real3a14 on disjoint stack','Native actual authored logic99 quit terminates cleanly or returns idle according to host policy;host shutdown replaces TOS restoration/termination','Active sound manager stop qualified separately;native authored quit here starts silent'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS authored native quit')


if __name__=='__main__':main()
