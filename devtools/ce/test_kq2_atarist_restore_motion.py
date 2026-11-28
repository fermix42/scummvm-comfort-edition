#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare controlled portable cold-restore timing with original rebuild evidence.

Only a disposable manual-slot save under this test's owned root is modified.
Original disks/scripts/resources and owner installations are never written.
This is a controlled serialization fixture, separate from gameplay regressions.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY,resources
from test_cli_client import Client
from test_kq2_atarist import enter_game,state,ego,wait_for


def object_offset(data):
    assert data[:4]==b'AGI:' and data[35] in (13,14,15) and data[36:40]==b'THMB'
    p=36+struct.unpack_from('>I',data,40)[0]
    p+=4+2+1+4+1+8+32+1+31+32+256
    p+=30+168+2+2+1+2+2
    count=struct.unpack_from('>h',data,p)[0]
    assert 0<count<256
    p+=2+2*count+39*3+1+24*40+256*5+256*3
    assert len(data)>p+34*256 and data[p+2]==0
    return p


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','extra','game','artifacts','original'):ap.add_argument('--'+name,type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['result']=='PASS' and original['original_interpreter_sha256']==IDENTITY
    assert not any((a.original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
    view0=next(data for nr,data in resources(disks,5) if nr==0)
    # Original metadata oracle used the same step/cycle header as actual ego view.
    assert list(view0[:2])==[1,1]
    root=(a.artifacts/'run').resolve();client=None;results=[]
    try:
        client=Client(a.exe.resolve(),root,a.extra.resolve());client.launch(a.game.resolve(),'atari','kq2','agi');enter_game(client)
        wait_for(client,lambda s:s['can_save']);before=state(client);e=ego(before)
        assert e['view']==0 and e['motion']==0 and e['direction']==0,e
        client.command('save',slot=1,description='Controlled movement restore fixture');client.close();client=None
        path=root/'saves/cli-game.001';assert path.resolve().is_relative_to(root)
        raw=gzip.decompress(path.read_bytes());offset=object_offset(raw)
        assert struct.unpack_from('>hh',raw,offset+3)==(e['x'],e['y']) and raw[offset+7]==0
        for i,case in enumerate(original['results']):
            data=bytearray(raw);data[offset+20:offset+23]=bytes(case['before'][k] for k in ('step','period','count'))
            path.write_bytes(gzip.compress(data,mtime=0));source_hash=hashlib.sha256(path.read_bytes()).hexdigest()
            client=Client(a.exe.resolve(),root,a.extra.resolve(),transcript=a.artifacts/f'cold-{i}.jsonl')
            client.launch(a.game.resolve(),'atari','kq2','agi');enter_game(client);client.command('load',slot=1)
            loaded=wait_for(client,lambda s:s['can_save'] and s['room']==1);obj=ego(loaded)
            got=dict(step=obj['step_size'],period=obj['cycle_time'],count=obj['cycle_count'])
            results.append(dict(before=case['before'],original_metadata=case['after'],compiled_cold=got,save_sha256=source_hash,object=obj))
            assert got==case['after'],results[-1]
            client.close();client=None
        report=dict(result='PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_report_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),results=results,limitations=['Valid controlled native-save timing bytes only; not whole original/CE save format or post-load movement-history equivalence'])
        (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS: original header-derived timing reset matches three compiled cold restores')
    except BaseException:
        if client:client.abort()
        raise

if __name__=='__main__':main()
