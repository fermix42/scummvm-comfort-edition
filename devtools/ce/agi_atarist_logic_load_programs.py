#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fixed complete VM load/global/call programs with actual disk-resource loading."""
import argparse,hashlib,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY,init_resource
from test_cli_client import Client
from test_kq2_atarist import enter_game
PROGRAMS=(bytes([54,0,3,30,1,0]),bytes([54,0,54,0,3,30,2,0]),bytes([79,0,79,99,3,30,3,0]),bytes([54,99,79,0,54,99,3,30,4,0]),bytes([54,0,64,99,3,30,99,0]),bytes([79,1,54,2,64,1,3,30,99,0]),bytes([54,1,54,2,54,1,3,30,6,0]))


def capture(prg,disks,directory,code,volume,lengths):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_PC,UC_M68K_REG_D0
    text,data=struct.unpack_from('>II',prg,2)
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    u.mem_write(0,prg[28:28+text+data]);u.reg_write(UC_M68K_REG_SR,0x2000)
    u.mem_write(0x90fa,struct.pack('>I',0x20000));u.mem_write(0x90c2,struct.pack('>I',0x60000))
    u.mem_write(0x12000,directory);u.mem_write(0x9066,struct.pack('>I',0x12000));u.mem_write(0x8bc6,b'\x01');u.mem_write(0x8bc8,bytes([volume])); reads=[]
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
    u.mem_write(0x18000,code);u.mem_write(0x909a,struct.pack('>I',0x18000));u.mem_write(0x7b35,b'\x01');u.mem_write(0x8485,bytes(256))
    call(0x564c,b'')
    count=struct.unpack('>H',bytes(u.mem_read(0x86fe,2)))[0];assert count<=4
    def loaded(at):
        pointer=struct.unpack('>I',bytes(u.mem_read(at,4)))[0];nr=u.mem_read(at+8,1)[0];assert pointer
        body=bytes(u.mem_read(pointer-2,lengths[nr]));return dict(resource=nr,length=len(body),sha256=hashlib.sha256(body).hexdigest())
    entries=[loaded(0x8b1a+i*10) for i in range(count)]
    global_loaded=bool(int.from_bytes(u.mem_read(0x8bb0,4),'big'));global_entry=loaded(0x8bb0) if global_loaded else None
    exclusive=u.mem_read(0x9144,1)[0] if u.mem_read(0x9120,1)[0] else -1
    return dict(entries=entries,global_entry=global_entry,exclusive=exclusive,new_room=u.mem_read(0x8492,1)[0],sentinel=u.mem_read(0x8485+30,1)[0],reads=reads)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts','decoded_original'):ap.add_argument('--'+n.replace('_','-'),type=Path,required=True)
    for n in ('exe','extra','reuse_original'):ap.add_argument('--'+n.replace('_','-'),type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)];decoded=json.loads(a.decoded_original.read_text());assert decoded['result']=='PASS' and decoded['disk_sha256']==[hashlib.sha256(x).hexdigest() for x in disks]
    lengths={x['resource']:x['length'] for x in decoded['results']};directory=init_resource(disks[0],3,True)
    if a.reuse_original:
        original=json.loads(a.reuse_original.read_text());assert original['original_interpreter_sha256']==IDENTITY;assert original['program_sha256']==[hashlib.sha256(x).hexdigest() for x in PROGRAMS]
    else:
        expected=[capture(prg,disks,directory,code,2 if i in (5,6) else 1,lengths) for i,code in enumerate(PROGRAMS)]
        original=dict(original_interpreter_sha256=IDENTITY,program_sha256=[hashlib.sha256(x).hexdigest() for x in PROGRAMS],results=expected,limitations=['Actual original564c VM,command dispatcher,3b24 loader and directory/sector/decrypt helpers; only1762 floppy-sector hardware boundary','Seven fixed valid resource programs; selected physical image preselected per program, initialized protection; no disk swap/error UI','Original arena allocation and native keyed cache intentionally differ; compare loaded content/list/global/exclusive/new-room/sentinel state, not addresses/free-memory notifications','Loaded authored logic bodies are not executed; full schedule/callee execution remains separate from command resource-binding comparison'])
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original resource VM programs',len(PROGRAMS));return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());rows=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for i,want in enumerate(original['results']):
            got=c.command('agi_fixtures',cases=[dict(kind='logic_load_program',resource=i)])['results'][0]
            for entry in got['entries']+([got['global_entry']] if got['global_entry'] is not None else []):
                data=bytes.fromhex(entry.pop('bytes'));entry['sha256']=hashlib.sha256(data).hexdigest();assert entry['length']==len(data)
            comparable={k:v for k,v in want.items() if k!='reads'};rows.append(dict(program=i,original=comparable,ce=got,equal=all(got[k]==v for k,v in comparable.items())))
        c.close()
    except BaseException:c.abort();raise
    failures=[x for x in rows if not x['equal']];report=dict(result='MISMATCH' if failures else 'PASS',cases=len(rows),mismatches=len(failures),comparisons=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=original['limitations'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(rows),len(failures));print(failures[:1])
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
