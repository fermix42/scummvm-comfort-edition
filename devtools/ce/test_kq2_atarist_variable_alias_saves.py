#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Cold restore/save coherent high-variable aliases in owned native slots.

Controlled serialized snapshots only; no original resource or owner save writes.
Original complete-program execution supplies the alias/readback expectations.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game,state,wait_for


def offsets(raw):
    assert raw[:4]==b'AGI:' and raw[35]==15 and raw[36:40]==b'THMB' and raw[-15:-11]==b'STM2'
    variables=36+struct.unpack_from('>I',raw,40)[0]+4+2+1+4+1+8+32+1+31+32
    return variables,variables+256+12


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','artifacts','original'):ap.add_argument('--'+n,type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['original_interpreter_sha256']==IDENTITY
    assert len(original['program_sha256'])==14 and not original['stubbed_helpers']
    # Original programs11/12/13 write/read full bytes through each alias.
    for program,index in ((11,250),(12,252),(13,254)):
        pairs=[(c,r) for c,r in zip(original['cases'],original['results']) if c['resource']==program]
        assert pairs and all(bytes.fromhex(r['variables'])[30]==c['value'] and bytes.fromhex(r['variables'])[index]==c['value'] for c,r in pairs)
    root=(a.artifacts/'run').resolve();client=None;results=[]
    try:
        client=Client(a.exe.resolve(),root,a.extra.resolve());client.launch(a.game.resolve(),'atari','kq2','agi');enter_game(client)
        wait_for(client,lambda s:s['can_save']);client.command('save',slot=1,description='Alias persistence source');client.close();client=None
        source=root/'saves/cli-game.001';raw=gzip.decompress(source.read_bytes());v,control=offsets(raw)
        assert struct.unpack_from('>h',raw,control)[0]==1
        for i,(player,direction,block) in enumerate(((2,3,2),(255,8,255),(0,0,0))):
            data=bytearray(raw);data[v+250]=player;data[v+252]=direction;data[v+254]=block
            struct.pack_into('>h',data,control,player);data[-11]=direction;data[-10]=int(bool(block))
            source.write_bytes(gzip.compress(data,mtime=0));before=hashlib.sha256(source.read_bytes()).hexdigest()
            client=Client(a.exe.resolve(),root,a.extra.resolve(),transcript=a.artifacts/f'cold-{i}.jsonl')
            client.launch(a.game.resolve(),'atari','kq2','agi');enter_game(client)
            wait_for(client,lambda s:s['can_load']);client.command('load',slot=1)
            got=state(client)
            expected=[player,direction,block]
            assert got['st_input_direction']==direction and got['player_control']==bool(player)
            assert got['st_block'][0]==block
            client.command('save',slot=2,description='Alias round trip');client.close();client=None
            saved=gzip.decompress((root/'saves/cli-game.002').read_bytes());sv,sc=offsets(saved)
            observed=[saved[sv+n] for n in (250,252,254)]
            assert observed==expected,(expected,observed)
            assert struct.unpack_from('>h',saved,sc)[0]==player
            assert saved[-11]==direction and saved[-10]==bool(block)
            assert hashlib.sha256(source.read_bytes()).hexdigest()==before
            results.append(dict(aliases=expected,loaded=observed,source_unchanged=True,native_version=15))
    except BaseException:
        if client:client.abort()
        raise
    report=dict(result='PASS',results=results,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_report_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),limitations=['Three coherent controlled native snapshots; no layout/version change','Original program suite establishes byte aliases, not native-format interoperability','Legacy independently stored movement booleans remain authoritative when raw bytes disagree; noncanonical bytes retained when truth is coherent','Sound completion targeting high aliases and other reserved aliases are separate contracts'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS: native15 cold restore/save preserves three byte aliases without overwriting source')


if __name__=='__main__':main()
