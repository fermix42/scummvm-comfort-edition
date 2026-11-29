#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original end/reverse.loop internal cel path with a dormant unloaded view.

Retained original loop bytes live in valid controlled memory. This establishes
logical command state without reproducing arbitrary stale arena data. Native
unloaded dormant geometry is retained safely until a real set.view rebuilds it.
"""
import argparse,hashlib,json,struct,itertools
from pathlib import Path
from agi_atarist_vm_readback import machine,command
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

def capture(prg,cases):
    u=machine(prg);u.mem_write(0x919a,struct.pack('>I',0x30000));u.mem_write(0x8706,struct.pack('>H',36))
    loop=bytes([3])+struct.pack('<HHH',7,10,13)+bytes([6,8,0])*3
    u.mem_write(0x40000,loop);rows=[]
    for c in cases:
        at=0x30000+28*66;u.mem_write(at,bytes(66));u.mem_write(at+4,struct.pack('>hh',40,100))
        u.mem_write(at+18,struct.pack('>I',0x40000));u.mem_write(at+22,struct.pack('>HH',c['value'],3))
        u.mem_write(at+42,struct.pack('>HH',6,8));u.mem_write(at+60,struct.pack('>H',(0,0x50,0x1052,0x8000)[c['flags']]))
        u.mem_write(0x8485+96,b'\1');command(u,[0x1e if c['resource'] else 0x1d,28,96])
        x,y=struct.unpack('>hh',u.mem_read(at+4,4));width,height=struct.unpack('>HH',u.mem_read(at+42,4))
        rows.append(dict(cel=int.from_bytes(u.mem_read(at+22,2),'big'),cycle=int.from_bytes(u.mem_read(at+56,2),'big'),flags=int.from_bytes(u.mem_read(at+60,2),'big'),notification=u.mem_read(0x8485+96,1)[0],parameter=u.mem_read(at+62,1)[0],x=x,y=y,width=width,height=height,view_loaded=bool(int.from_bytes(u.mem_read(at+10,4),'big'))))
    return rows

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('exe','extra','game','reuse-original'):p.add_argument('--'+n,type=Path)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    cases=[dict(kind='dormant_cycle',resource=r,value=v,flags=f) for r,v,f in itertools.product(range(2),range(3),range(4))]
    if a.reuse_original:
        o=json.loads(a.reuse_original.read_text());assert o['original_interpreter_sha256']==IDENTITY and o['cases']==cases
    else:o=dict(original_interpreter_sha256=IDENTITY,cases=cases,results=capture(prg,cases),limitations=['Actual command dispatcher,05d4/061c and6ec8/6f42 execute,no helper stubs','Null view base and retained loop metadata in controlled valid memory;three equal6x8 cels;not arbitrary stale original arena reproduction'])
    (a.artifacts/'original.json').write_text(json.dumps(o,indent=2)+'\n')
    if not a.exe:print('Original24 dormant cycle states');return
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        actual=c.command('agi_fixtures',cases=cases)['results'];c.close()
    except BaseException:c.abort();raise
    rows=[dict(input=i,original=w,ce=g,equal=all(g[k]==v for k,v in w.items())) for i,w,g in zip(cases,o['results'],actual)]
    assert len(actual)==len(cases);failures=[r for r in rows if not r['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',cases=len(rows),mismatches=len(failures),first_divergence=failures[:1],comparisons=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),limitations=o['limitations']+['Native unloaded dormant objects keep prior geometry;logical start cel/cycle/flags/parameter/notification match;no forced view load or drawing','Live loaded objects retain strict normal resource checks and original-derived setCel path'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(rows),len(failures))
    if failures:raise SystemExit(1)

if __name__=='__main__':main()
