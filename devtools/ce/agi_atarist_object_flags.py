#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Finite actual-dispatch state checks for fifteen object flag/position commands."""
import argparse,hashlib,json,struct,itertools
from pathlib import Path
from agi_atarist_vm_readback import machine,command
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

OPS=(0x18,0x19,0x24,0x25,0x2a,0x2b,0x30,0x31,0x33,0x34,0x35,0x37,0x49,0x4a,0x4c)


def original(prg,cases):
    u=machine(prg);u.mem_write(0x919a,struct.pack('>I',0x30000));rows=[]
    for c in cases:
        phases=[];nr=c['object'];v=c['value'];at=0x30000+nr*66
        for op in OPS:
            u.mem_write(at,bytes(66));u.mem_write(at+4,struct.pack('>hh',42,100));u.mem_write(at+58,struct.pack('>HH',4,c['flags']))
            u.mem_write(0x8706,struct.pack('>H',36));u.mem_write(0x8485+20,bytes([v,255-v]))
            args=[nr,v,255-v] if op==0x18 else [nr,20,21] if op==0x19 else [nr,v] if op==0x30 else [v] if op==0x33 else [nr]
            command(u,[op]+args)
            x,y=struct.unpack('>hh',u.mem_read(at+4,4));priority,flags=struct.unpack('>HH',u.mem_read(at+58,4))
            phases.append(dict(opcode=op,x=x,y=y,priority=priority,flags=flags,horizon=int.from_bytes(u.mem_read(0x8706,2),'big')))
        rows.append(dict(phases=phases))
    return rows


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','game','reuse-original'):p.add_argument('--'+n,type=Path)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='object_flags',object=n,value=v,flags=f) for n,v,f in itertools.product((0,1,7),(0,1,15,127,128,255),(0,1,0x70,0x7f,0xff))]
    identity=dict(original_interpreter_sha256=IDENTITY,opcodes=list(OPS),cases=cases)
    if a.reuse_original:
        o=json.loads(a.reuse_original.read_text());assert all(o[k]==v for k,v in identity.items())
    else:o=dict(**identity,results=original(prg,cases))
    (a.artifacts/'original.json').write_text(json.dumps(o,indent=2)+'\n')
    if not a.exe:print('Original',len(cases)*len(OPS),'command states');return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());rows=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for start in range(0,len(cases),16):
            got=c.command('agi_fixtures',cases=cases[start:start+16])['results']
            for case,want,result in zip(cases[start:start+16],o['results'][start:start+16],got):rows.append(dict(input=case,original=want,ce=result,equal=result['phases']==want['phases']))
        c.close()
    except BaseException:c.abort();raise
    failures=[r for r in rows if not r['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',contexts=len(cases),command_states=len(cases)*len(OPS),mismatches=len(failures),first_divergence=failures[:1],comparisons=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=['Original full command decoding,no helper stubs;compiled real production handlers with restored owned objects','Three valid original object indices,six operand values,five flag masks;downstream raster for invalid priority/coordinates separately safe host handling','Original signed-index flag handlers on128..255 are unsafe and intentionally not reproduced;all256 indices qualified for unsigned readback commands separately'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],report['command_states'],len(failures))
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
