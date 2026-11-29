#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bounded object readback and actual resource-command lifecycle qualification.

Original commands/allocators/loaders execute. Only floppy sector hardware is
supplied. Native fixed fixtures invoke the production dispatch handlers. Cache
ownership is explicitly a host boundary, not identical historical arena state.
"""
import argparse, hashlib, json, struct
from pathlib import Path
from audit_agi_atarist import IDENTITY, init_resource, resource
from test_cli_client import Client
from test_kq2_atarist import enter_game


def machine(prg):
    from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN
    from unicorn.m68k_const import UC_CPU_M68K_M68000, UC_M68K_REG_SR
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    text,data=struct.unpack_from('>II',prg,2);u.mem_write(0,prg[28:28+text+data]);u.reg_write(UC_M68K_REG_SR,0x2000)
    return u


def call(u,pc,args=b''):
    from unicorn.m68k_const import UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    u.reg_write(UC_M68K_REG_A7,0x70000);u.mem_write(0x70000,struct.pack('>I',0x7ff00)+args)
    u.emu_start(pc,0x7ff00,count=2000000)
    assert u.reg_read(UC_M68K_REG_PC)==0x7ff00,hex(u.reg_read(UC_M68K_REG_PC))
    return u.reg_read(UC_M68K_REG_D0)


def command(u,code):
    u.mem_write(0x18000,bytes(code)+b'\0');call(u,0x4c,struct.pack('>I',0x18000))


def readbacks(prg,cases):
    u=machine(prg);u.mem_write(0x919a,struct.pack('>I',0x30000));out=[]
    for c in cases:
        nr=c['object'];a=c['value'];b=c['value2'];at=0x30000+nr*66
        u.mem_write(at,bytes(66));u.mem_write(at+4,struct.pack('>hh',a,b));u.mem_write(at+58,b'\0\4')
        u.mem_write(0x8485,bytes(256));u.mem_write(0x8485+20,bytes([a]))
        command(u,[0x1a,nr,30,31,0x4d,nr,20,0x48,nr,32])
        x,y,p=bytes(u.mem_read(0x8485+30,3));flags=int.from_bytes(u.mem_read(at+60,2),'big')
        out.append(dict(x=x,y=y,priority=p,fixed=bool(flags&4)))
    return out


def resources(prg,disks,t,nr):
    from unicorn import UC_HOOK_CODE
    from unicorn.m68k_const import UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    u=machine(prg);reads=[]
    directory=init_resource(disks[0],4 if t else 5,True);packed=directory[nr*3:nr*3+3]
    u.mem_write(0x12000,directory);u.mem_write(0x906e if t else 0x906a,struct.pack('>I',0x12000))
    u.mem_write(0x90fa,struct.pack('>I',0x20000));u.mem_write(0x90c2,struct.pack('>I',0x60000))
    u.mem_write(0x8bc6,b'\1');u.mem_write(0x8bc8,bytes([packed[0]>>6]));u.mem_write(0x8485+20,bytes([nr]))
    x,y,z=packed;at=(((x&63)*2+((y>>1)&1))*9+(y>>2)-1)*512+((y&1)<<8)+z
    body=resource(disks[x>>6==2],at,True)
    def hardware(cpu,pc,size,unused):
        if pc!=0x1762:return
        sp=cpu.reg_read(UC_M68K_REG_A7);ret,op,buf,track,sector,count=struct.unpack('>IHIHHH',bytes(cpu.mem_read(sp,16)))
        head=cpu.mem_read(0x7b32,1)[0];volume=cpu.mem_read(0x9052,1)[0]
        assert op==8 and head in (0,1) and 1<=sector<=9 and 1<=count<=9
        start=((track*2+head)*9+sector-1)*512;payload=disks[volume==2][start:start+count*512];assert len(payload)==count*512
        cpu.mem_write(buf,payload);reads.append(dict(volume=volume,track=track,head=head,sector=sector,count=count))
        cpu.reg_write(UC_M68K_REG_D0,0);cpu.reg_write(UC_M68K_REG_A7,sp+4);cpu.reg_write(UC_M68K_REG_PC,ret)
    u.hook_add(UC_HOOK_CODE,hardware);phases=[]
    for phase in range(3):
        command(u,[(0x57 if t else 0x56) if phase==2 else (0x38 if t else 0x09),20 if t else nr])
        pointer=int.from_bytes(u.mem_read(0x867e+2 if t else 0x8732+nr*4,4),'big')
        row=dict(pointer=pointer,arena_end=int.from_bytes(u.mem_read(0x90fa,4),'big'),reads=len(reads))
        if phase!=2:
            data=bytes(u.mem_read(pointer,len(body)));assert data==body
            row.update(length=len(data),sha256=hashlib.sha256(data).hexdigest())
        else:assert pointer==0xffffffff
        phases.append(row)
    if not t:assert phases[0]['reads']==phases[1]['reads']
    return dict(type=t,resource=nr,phases=phases,reads=reads)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter','game','artifacts'):p.add_argument('--'+name,type=Path,required=True)
    for name in ('exe','extra','reuse-original'):p.add_argument('--'+name,type=Path)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
    cases=[dict(kind='object_readback',object=nr,value=v,value2=255-v) for nr in (0,1,255) for v in range(256)]
    cases += [dict(kind='object_readback',object=nr,value=42,value2=123) for nr in range(256)]
    rcases=[dict(kind='resource_lifecycle',value=t,resource=n) for t in (0,1) for n in range(3) if not(t and n==0)]
    identity=dict(original_interpreter_sha256=IDENTITY,disk_sha256=[hashlib.sha256(d).hexdigest() for d in disks],cases=cases,resource_cases=rcases)
    if a.reuse_original:
        original=json.loads(a.reuse_original.read_text());assert all(original[k]==v for k,v in identity.items())
    else:original=dict(**identity,readbacks=readbacks(prg,cases),resources=[resources(prg,disks,c['value'],c['resource']) for c in rcases])
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original',len(cases),'readbacks,',len(rcases),'resource sequences');return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());rows=[];rrows=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for start in range(0,len(cases),32):
            got=c.command('agi_fixtures',cases=cases[start:start+32])['results']
            for want,result in zip(original['readbacks'][start:start+32],got):rows.append(all(result[k]==v for k,v in want.items()))
        for case,want in zip(rcases,original['resources']):
            got=c.command('agi_fixtures',cases=[case])['results'][0]
            for phase in (0,1,3):assert got['phases'][phase]==dict(loaded=True,usable=True,length=want['phases'][min(phase,1)]['length'])
            assert got['phases'][2]['loaded']==bool(case['value']) # Native picture cache retained;view released.
            rrows.append(dict(input=case,ce=got,original=want))
        c.close()
    except BaseException:c.abort();raise
    report=dict(result='PASS' if all(rows) else 'MISMATCH',readback_cases=len(rows),readback_mismatches=rows.count(False),resource_sequences=len(rrows),resources=rrows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=['Readbacks all object indices and all byte values across three indices;isolated native actual handlers,original full command decoding','Priority byte roundtrip,not invalid priority raster memory behavior','Resource actual original command/loader/arena helpers,only1762 sector hardware supplied;native production handlers with detached/restored resource owners','Original discard marks arena tail invalid and publishes free-memory estimate;native view freed,picture retained in keyed cache. Native cache policy intentional,not historical arena equality','Native post-discard readiness compared to original independently fresh loaded resource;no unsafe original dereference of discarded pointer. Resource content/graphics independently qualified byF49/WP5'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(rows),'readbacks,',len(rrows),'resource sequences')
    if not all(rows):raise SystemExit(1)


if __name__=='__main__':main()
