#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original inventory resource initialization versus compiled startup data."""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
from extract_kq2_atarist import resource
from test_cli_client import Client
from test_kq2_atarist import enter_game


def capture(prg,disks,descriptor):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    u.mem_write(0,prg[28:28+text+data]);u.reg_write(UC_M68K_REG_SR,0x2000)
    u.mem_write(0x90fa,struct.pack('>I',0x20000));u.mem_write(0x90c2,struct.pack('>I',0x60000))
    u.mem_write(0x91a6,descriptor);u.mem_write(0x8bc6,b'\x01');u.mem_write(0x8bc8,b'\x01');reads=[]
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
    call(0x2fde,struct.pack('>I',0x91a6))
    pointer=int.from_bytes(u.mem_read(0x90fe,4),'big');count=int.from_bytes(u.mem_read(0x91f8,2),'big');assert pointer and count==85
    rows=[]
    for nr in range(count):
        offset,location=struct.unpack('>HH',bytes(u.mem_read(pointer+nr*4,4)));name=bytearray()
        for at in range(100):
            ch=u.mem_read(pointer+offset+at,1)[0]
            if not ch:break
            name.append(ch)
        else:raise AssertionError('Unterminated original inventory name')
        rows.append(dict(name=bytes(name).hex(),location=location))
    return dict(objects=rows,reads=reads)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','reuse_original'):ap.add_argument('--'+n.replace('_','-'),type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
    original=json.loads(a.reuse_original.read_text()) if a.reuse_original else dict(original_interpreter_sha256=IDENTITY,result=capture(prg,disks,resource(disks[0],4096,True)[8:16]),limitations=['Actual original2fde inventory initialization,resource reads,allocation,offset/location expansion and name copy; only1762 immutable-sector hardware boundary','All85 initial object slots,names and locations; no inventory UI selection/raster or arbitrary altered inventory state comparison'])
    assert original['original_interpreter_sha256']==IDENTITY
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original inventory slots',len(original['result']['objects']));return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        got=c.command('agi_fixtures',cases=[dict(kind='inventory_data')])['results'][0]
        equal=got['objects']==original['result']['objects'];c.close()
    except BaseException:c.abort();raise
    report=dict(result='PASS' if equal else 'MISMATCH',objects=len(got['objects']),equal=equal,ce=got,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_capture_sha256=hashlib.sha256(a.reuse_original.read_bytes()).hexdigest() if a.reuse_original else None,limitations=original['limitations'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],report['objects'])
    if not equal:raise SystemExit(1)


if __name__=='__main__':main()
