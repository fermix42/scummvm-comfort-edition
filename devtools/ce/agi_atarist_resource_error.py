#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Known dangling logic98: original low-level failure and safe native rejection."""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY,init_resource
from test_cli_client import Client
from test_kq2_atarist import enter_game,wait_for


def capture(prg,disks,packed):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    u.mem_write(0,prg[28:28+text+data]);u.reg_write(UC_M68K_REG_SR,0x2000)
    u.mem_write(0x90fa,struct.pack('>I',0x20000));u.mem_write(0x90c2,struct.pack('>I',0x60000))
    u.mem_write(0x10000,packed);u.mem_write(0x8bc6,b'\x01');u.mem_write(0x8bc8,bytes([packed[0]>>6])); reads=[]
    def hook(cpu,pc,size,context):
        if pc!=0x1762:return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret,op,buf,track,sector,count=struct.unpack('>IHIHHH',bytes(cpu.mem_read(sp,16)))
        head=cpu.mem_read(0x7b32,1)[0];volume=cpu.mem_read(0x9052,1)[0]
        assert op==8 and head in (0,1) and 1<=sector<=9 and 1<=count<=9,(op,head,track,sector,count)
        at=((track*2+head)*9+sector-1)*512;disk=disks[volume==2];payload=disk[at:at+count*512];assert len(payload)==count*512
        cpu.mem_write(buf,payload);reads.append(dict(volume=volume,track=track,head=head,sector=sector,count=count))
        cpu.reg_write(UC_M68K_REG_D0,0);cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hook)
    def call(pc,args):
        u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x7ff00)+args);u.emu_start(pc,0x7ff00,count=2000000)
        assert u.reg_read(UC_M68K_REG_PC)==0x7ff00,hex(u.reg_read(UC_M68K_REG_PC));return u.reg_read(UC_M68K_REG_D0)
    descriptor=call(0x61dc,struct.pack('>I',0x10000));assert descriptor
    pointer=call(0x5a4c,struct.pack('>III',descriptor,0,0x11000))
    result=dict(pointer=pointer,error=u.mem_read(0x8bca,1)[0],arena_end=int.from_bytes(u.mem_read(0x90fa,4),'big'),reads=reads)
    assert result['pointer']==0 and result['error']==2 and result['arena_end']==0x20000,result
    return result


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','reuse_original'):ap.add_argument('--'+n.replace('_','-'),type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)];directory=init_resource(disks[0],3,True)
    original=json.loads(a.reuse_original.read_text()) if a.reuse_original else dict(original_interpreter_sha256=IDENTITY,result=capture(prg,disks,directory[98*3:99*3]),limitations=['Actual original61dc and5a4c on supplied dangling logic98;1762 immutable-sector hardware boundary','Low-level bad-header return0/error2/arena rollback only; outer59e2 retry/prompt UI is excluded','Native structured rejection is a safe host disposition, not original UI equality'])
    assert original['original_interpreter_sha256']==IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original dangling98',original['result']);return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c);wait_for(c,lambda s:s['can_save'] and not s['v1_variables'][13])
        before=c.command('inspect')['adapter'];error=c.command('resource_messages',logic=98,check=False)
        assert error['ok'] is False and error['error']=='logic_resource_load_failed',error
        after=c.command('inspect')['adapter'];preserved={k:before[k]==after[k] for k in ('room','v1_logics','st_loaded_views','st_registration_slots','st_input_direction','st_key_direction')};assert all(preserved.values()),preserved
        assert after['can_save'] and after['can_load'];c.command('save',slot=2,description='After known resource rejection');c.command('load',slot=2);c.close()
    except BaseException:c.abort();raise
    report=dict(result='PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original=original['result'],native_error=error,preserved=preserved,native_save_load_after_rejection=True,limitations=original['limitations'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS known resource rejection and continuation')


if __name__=='__main__':main()
