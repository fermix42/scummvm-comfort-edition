#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original sound completion aliases versus compiled SoundMgr boundaries.

Original start/driver completion executes; GIaccess is a register-file boundary.
Native start and completion callback execute in the current SoundMgr; callback
delivery is explicit, not a claim about hardware timer/PCM equivalence.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from agi_atarist_sound_differential import capture,resources
from test_kq2_atarist_variable_alias_saves import offsets
from test_cli_client import Client
from test_kq2_atarist import enter_game,wait_for


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','extra','artifacts'):ap.add_argument('--'+n,type=Path,required=True)
    ap.add_argument('--exe',type=Path);ap.add_argument('--original-only',action='store_true')
    ap.add_argument('--reuse-original',type=Path)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    if a.reuse_original:
        report=json.loads(a.reuse_original.read_text());assert report['original_interpreter_sha256']==IDENTITY
        expected=report['results']
    else:
        sound=resources(a.game)[0];expected=[]
        for alias in (250,252,254):
            got=capture(prg,sound,1,0,alias)
            expected.append(dict(alias=alias,started=got['started'],finished=got['finished'],completion_tick=got['completion_tick']))
    provenance=dict(original_interpreter_sha256=IDENTITY,results=expected,limitations=['Original6652 start and66fc/3a14 natural completion; GIaccess register-file hardware boundary','Only sound0 and three fixed aliased completion variables; no PCM/timer/replacement/explicit-stop qualification'])
    (a.artifacts/'original.json').write_text(json.dumps(provenance,indent=2)+'\n')
    if a.original_only:print('Original sound aliases',expected);return
    assert a.exe
    client=None;comparisons=[]
    try:
        for i,want in enumerate(expected):
            client=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve(),transcript=a.artifacts/f'case-{i}.jsonl')
            client.launch(a.game.resolve(),'atari','kq2','agi');enter_game(client);wait_for(client,lambda s:s['can_save'])
            got=client.command('agi_fixtures',cases=[dict(kind='sound_alias',resource=i)])['results'][0]
            assert got['started']==want['started'] and got['finished']==want['finished'],(want,got)
            assert got['pending_after_save']==want['started']
            saved=gzip.decompress((client.root/'saves/cli-game.003').read_bytes());v,control=offsets(saved)
            aliases=[saved[v+j] for j in (250,252,254)];assert aliases==want['finished'],(want,aliases)
            assert int.from_bytes(saved[control:control+2],'big')==aliases[0]
            assert saved[-11]==aliases[1] and saved[-10]==bool(aliases[2])
            comparisons.append(dict(original=want,ce=got,saved_aliases=aliases,equal=True))
            client.close();client=None
    except BaseException:
        if client:client.abort()
        raise
    report=dict(result='PASS',comparisons=comparisons,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_interpreter_sha256=IDENTITY,limitations=provenance['limitations']+['Actual native SoundMgr start/completion callback and native slot3 backend; explicit callback delivery, no timer equivalence claim','Saved snapshot completes pending notification coherently without changing live pending state; source resources/gameplay state restored; stopped audio diagnostic history retained, each case uses a fresh process'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS: sound completion aliases and non-mutating native snapshots')


if __name__=='__main__':main()
