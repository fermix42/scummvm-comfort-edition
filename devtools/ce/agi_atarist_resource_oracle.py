#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute original packed directory decoding, sector assembly and allocation.

The floppy wrapper1762 reads from immutable raw disk images. Copy-protection
handshake is initialized successful, current volume selected without a UI prompt.
This does not qualify controller/protection hardware or disk-error UI.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY,init_resource,resource


def capture(prg,disks,packed,logic_id=None):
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
    pointer=call(0x5a4c,struct.pack('>III',descriptor,0,0x11000));assert pointer==0x20000,hex(pointer)
    length=struct.unpack('>H',bytes(u.mem_read(0x11000,2)))[0];body=bytes(u.mem_read(pointer,length))
    result=dict(length=length,sha256=hashlib.sha256(body).hexdigest(),reads=reads,arena_end=struct.unpack('>I',bytes(u.mem_read(0x90fa,4)))[0])
    if logic_id is not None:
        u.mem_write(0x90fa,struct.pack('>I',0x20000));u.mem_write(0x9066,struct.pack('>I',0x12000))
        u.mem_write(0x12000+logic_id*3,packed);reads.clear()
        loaded=call(0x3b24,struct.pack('>HI',logic_id,0x13000));assert loaded==0x20000
        descriptor=bytes(u.mem_read(0x13000,10));code,messages,nr,count=struct.unpack('>IIBB',descriptor)
        assert code==loaded+2 and nr==logic_id
        decoded=bytes(u.mem_read(loaded,length));bytecode_length=int.from_bytes(decoded[:2],'little')
        assert messages==loaded+bytecode_length+3
        result['decoded']=dict(length=length,sha256=hashlib.sha256(decoded).hexdigest(),bytecode_length=bytecode_length,message_count=count,resource=nr)
        result['decode_reads']=list(reads)
    return result


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)];rows=[]
    for kind,index in [('logic',3),('picture',4),('view',5),('sound',6)]:
        directory=init_resource(disks[0],index,True)
        for nr in range(len(directory)//3):
            packed=directory[nr*3:nr*3+3]
            x,y,z=packed
            if packed==b'\xff\xff\xff':continue
            at=(((x&63)*2+((y>>1)&1))*9+(y>>2)-1)*512+((y&1)<<8)+z
            try:expected=resource(disks[x>>6==2],at,True)
            except ValueError:
                assert kind=='logic' and nr==98, (kind,nr,hex(at))
                continue # Preserved dangling directory entry, not valid corpus.
            got=capture(prg,disks,directory[nr*3:nr*3+3]);want=hashlib.sha256(expected).hexdigest();assert got['length']==len(expected) and got['sha256']==want,(kind,nr,got,len(expected),want)
            rows.append(dict(kind=kind,resource=nr,**got))
    report=dict(result='PASS',original_interpreter_sha256=IDENTITY,disk_sha256=[hashlib.sha256(x).hexdigest() for x in disks],results=rows,limitations=['Original61dc directory decode,5a4c resource assembly,3c82 allocation and3e76 copies execute','1762 floppy hardware wrapper provides immutable raw sectors; initialized successful protection and selected volume; no hardware/protection/error-UI claim','Valid corpus only; native compiled loader comparison pending'])
    (a.artifacts/'original.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS original resource bodies',len(rows))


if __name__=='__main__':main()
