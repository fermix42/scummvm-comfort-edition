#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original add.to.pic VM/static composition versus compiled production handler."""
import argparse,hashlib,itertools,json,struct
from pathlib import Path
from audit_agi_atarist import IDENTITY,resources
from agi_atarist_frames_differential import logical,rle
from test_cli_client import Client
from test_kq2_atarist import enter_game
VIEWS=(21,0,124,55) # Actual4x4,6x32,49x22,20x75 cels, loop0/cel0.


def capture(prg,disks,cases):
    from unicorn import Uc,UC_ARCH_M68K,UC_MODE_BIG_ENDIAN,UC_HOOK_CODE
    from unicorn.m68k_const import UC_CPU_M68K_M68000,UC_M68K_REG_SR,UC_M68K_REG_A7,UC_M68K_REG_A6,UC_M68K_REG_PC
    text,data=struct.unpack_from('>II',prg,2);image=prg[28:28+text+data]
    u=Uc(UC_ARCH_M68K,UC_MODE_BIG_ENDIAN);u.ctl_set_cpu_model(UC_CPU_M68K_M68000);u.mem_map(0,0x100000)
    views=dict(resources(disks,5));results=[];observed={}
    def hook(cpu,pc,size,unused):
        if pc==0x1190:
            obj=cpu.reg_read(UC_M68K_REG_A6)-66
            observed.update(x=int.from_bytes(cpu.mem_read(obj+4,2),'big'),y=int.from_bytes(cpu.mem_read(obj+6,2),'big'),priority=int.from_bytes(cpu.mem_read(obj+0x3a,2),'big'))
    u.hook_add(UC_HOOK_CODE,hook)
    def call(pc):
        u.reg_write(UC_M68K_REG_SR,0x2000);u.reg_write(UC_M68K_REG_A7,0xf0000);u.mem_write(0xf0000,struct.pack('>I',0xeff00));u.emu_start(pc,0xeff00,count=2000000)
        assert u.reg_read(UC_M68K_REG_PC)==0xeff00,hex(u.reg_read(UC_M68K_REG_PC))
    for case in cases:
        u.mem_write(0,image);u.mem_write(text+data,bytes(0x9400-text-data));u.mem_write(0xef000,bytes(0x1100));observed.clear()
        for vector,target in ((0x33c0,0x7404),(0x33c6,0x748c),(0x33cc,0x74d8),(0x33d2,0x758c)):u.mem_write(vector+2,struct.pack('>I',target))
        u.mem_write(0x902c,struct.pack('>III',0x40000,0x50000,0x50000+26880));u.mem_write(0x842a,struct.pack('>I',0x70000));u.mem_write(0x8d9a,struct.pack('>168H',*(160*y for y in range(168))))
        u.mem_write(0x919a,struct.pack('>I',0x26000));u.mem_write(0x8706,struct.pack('>H',36));u.mem_write(0x7b35,b'\x01');call(0x1bec)
        nr=VIEWS[case['resource']];u.mem_write(0x20000,views[nr]);u.mem_write(0x8732+nr*4,struct.pack('>I',0x20000))
        u.mem_write(0x40000,struct.pack('>4H',65535,65535,0,0)*(26880//8));u.mem_write(0x50000,bytes([case['value2']])*26880)
        x=(155,153,110,139)[case['resource']] if case.get('flags',0) else 8
        count=1+case.get('drawn',0);code=bytes([50,nr,0,0,x,100,case['value']])*count+bytes(1);u.mem_write(0x18000,code);u.mem_write(0x909a,struct.pack('>I',0x18000));call(0x564c)
        assert int.from_bytes(u.mem_read(0x8702,2),'big')==count
        results.append(dict(visual=rle(logical(u,0x40000)),priority=rle(bytes(u.mem_read(0x50000,26880))),object=dict(observed),stack_added=count))
    return results


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','reuse_original','extend_from'):ap.add_argument('--'+n.replace('_','-'),type=Path)
    ap.add_argument('--replay-recorded',action='store_true',help='Native restore dispatcher replays actual recorded static calls on reset planes')
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='add_to_pic',resource=view,value=priority,value2=background) for view,priority,background in itertools.product(range(4),(0,14),(4,10))]
    base_cases=list(cases)
    for edge,repeat in ((1,0),(0,1),(1,1)):
        cases.extend([dict(case,**({'flags':1} if edge else {}),**({'drawn':1} if repeat else {})) for case in base_cases])
    if a.reuse_original:
        original=json.loads(a.reuse_original.read_text());assert original['cases']==cases and original['original_interpreter_sha256']==IDENTITY
    else:
        disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
        if a.extend_from:
            base=json.loads(a.extend_from.read_text());assert base['cases']==base_cases and base['original_interpreter_sha256']==IDENTITY
            results=base['results']+capture(prg,disks,cases[len(base_cases):])
        else:results=capture(prg,disks,cases)
        original=dict(original_interpreter_sha256=IDENTITY,cases=cases,results=results,limitations=['Actual original564c/098a VM command,10b8 placement,27c8 relocation,1cca static drawing/control box,sorting/restoration/publication; no helper stubs','Actual view payloads preloaded; loop0/cel0,y100,x8 or right-edge-fitting,one/two repeated calls,auto/fixed14,two flat priority backgrounds,empty actors','Original16-color dispatch targets selected as platform initialization; logical indices/priority planes compared, not physical display timing','Four actual view dimensions include smallest area,widest,tallest and ego; all946 individual cels already independently qualified'])
    (a.artifacts/'original.json').write_text(json.dumps(original,indent=2)+'\n')
    if not a.exe:print('Original add.to.pic',len(cases));return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());actual=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for case in cases:actual.extend(c.command('agi_fixtures',cases=[dict(case,**({'replay':1} if a.replay_recorded else {}))])['results'])
        c.close()
    except BaseException:c.abort();raise
    rows=[dict(input=case,original=want,ce={k:got[k] for k in want},equal=all(got[k]==v for k,v in want.items())) for case,want,got in zip(cases,original['results'],actual)]
    failures=[x for x in rows if not x['equal']];report=dict(result='MISMATCH' if failures else 'PASS',cases=len(cases),mismatches=len(failures),comparisons=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=original['limitations'],replay_recorded=a.replay_recorded)
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(cases),len(failures))
    if failures:print('first mismatch',failures[0]['input'],[k for k in failures[0]['original'] if failures[0]['original'][k]!=failures[0]['ce'][k]]);raise SystemExit(1)


if __name__=='__main__':main()
