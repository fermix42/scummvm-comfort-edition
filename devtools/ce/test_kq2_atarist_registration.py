#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""F27 original-derived lifecycle and real modern/legacy cold-save regressions.

Only owned disposable save files are copied/corrupted. Original game resources,
accepted installations and source legacy saves are never modified.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game,key,state,wait_for,ego


def registry(s):
    return dict(legacy=s['st_registration_legacy'],count=s['st_registration_count'],slots=s['st_registration_slots'])


def settled(c):
    return wait_for(c,lambda s:s['can_save'] and s['inner_loop']==-1 and s['v1_variables'][13]==0 and s['v1_variables'][15]==0)


def pose(s):
    e=ego(s)
    return dict(room=s['room'],x=e['x'],y=e['y'],view=e['view'])


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','old-exe','extra','game','artifacts','original-lifecycle','original-live'):
        ap.add_argument('--'+name,type=Path,required=True)
    args=ap.parse_args()
    args.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(args.original_lifecycle.read_text(encoding='utf-8'))
    live=json.loads(args.original_live.read_text(encoding='utf-8'))
    assert original['original_interpreter_sha256']==live['original_interpreter_sha256']==IDENTITY
    assert original['result']==live['result']=='PASS' and live['source_disks_unchanged']
    for source in (args.original_lifecycle,args.original_live):
        assert not any((source.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
    report=dict(result='INCOMPLETE',exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        old_exe_sha256=hashlib.sha256(args.old_exe.read_bytes()).hexdigest(),
        original_lifecycle_sha256=hashlib.sha256(args.original_lifecycle.read_bytes()).hexdigest(),
        original_live_sha256=hashlib.sha256(args.original_live.read_bytes()).hexdigest())
    c=None
    try:
        # Produce a genuine version12 save with the older executable, using real input.
        c=Client(args.old_exe.resolve(),args.artifacts/'old-run',args.extra.resolve())
        c.launch(args.game.resolve(),'atari','kq2','agi')
        enter_game(c)
        key(c,275)
        wait_for(c,lambda s:s['room']==2 and s['can_save'],seconds=30)
        key(c,275)
        c.command('advance',frames=3)
        legacy_state=state(c)
        expected_legacy=pose(legacy_state)
        c.command('save',slot=2,description='Original version12 compatibility')
        c.close();c=None
        old_save=args.artifacts/'old-run/saves/cli-game.002'
        old_hash=hashlib.sha256(old_save.read_bytes()).hexdigest()
        assert gzip.decompress(old_save.read_bytes())[35]==12
        report['legacy_source']=dict(sha256=old_hash,pose=expected_legacy,version=12)
        root=args.artifacts/'new-run'
        def launch(transcript=None):
            nonlocal c
            c=Client(args.exe.resolve(),root,args.extra.resolve(),transcript=transcript)
            c.launch(args.game.resolve(),'atari','kq2','agi')
            enter_game(c)
            return settled(c)
        current=launch()
        expected_live=live['after_restart']['registration']
        expected_slots=expected_live['slots'][:]
        while expected_slots and expected_slots[-1] is None:expected_slots.pop()
        assert registry(current)==dict(legacy=False,count=expected_live['active_count'],slots=expected_slots),current
        assert (ego(current)['x'],ego(current)['y'])==(live['after_restart']['ego']['x'],live['after_restart']['ego']['y']),pose(current)
        assert all(o['identity']==o['id'] for o in current['objects'])
        # Actual production room-reset/retained-tail/serializer fixture expectations
        # are normalized from independently executed original code, not CE models.
        fixture=c.command('agi_fixtures',cases=[dict(kind='registry_lifecycle')])['results'][0]
        assert fixture['initialization']==original['initialization2ea8'][0]['after']
        room=original['new_room_prefix417c_to4218']
        assert fixture['room_prefix']==room['after']
        expected_objects=[dict(id=o['id'],flags=o['flags'],direction=o['direction'],motion=o['motion'],
            cycle=o['cycle'],view_present=bool(o['view_pointer']),cel_present=bool(o['cel_pointer']))
            for o in room['after_objects']]
        assert fixture['room_objects']==expected_objects,(fixture['room_objects'],expected_objects)
        tail={k:v for k,v in original['retained_tail_ai'].items() if k not in ('helpers','limitation')}
        assert fixture['retained_tail_ai']==fixture['after_restore_ai']==tail,(fixture,tail)
        for field in ('roundtrip','corruptions_rejected','failed_read_unchanged','legacy_roundtrip','restart_clears_legacy'):
            assert fixture[field],(field,fixture)
        assert fixture['corruption_cases']==271
        report['lifecycle_fixture']=fixture
        current=settled(c)
        modern_pose,modern_registry=pose(current),registry(current)
        c.command('save',slot=1,description='Version15 original registration state')
        modern=root/'saves/cli-game.001'
        modern_bytes=gzip.decompress(modern.read_bytes())
        assert modern_bytes[35]==15 and modern_bytes[-280:-276]==b'STO1'
        assert modern_bytes[-276]==0
        c.close();c=None
        launch(args.artifacts/'modern-cold.jsonl')
        c.command('load',slot=1)
        loaded=settled(c)
        assert pose(loaded)==modern_pose and registry(loaded)==modern_registry
        report['modern_cold_restore']=dict(pose=pose(loaded),registration=registry(loaded),version=15)
        # Structural registry corruption is rejected before changing live objects/list.
        malformed=[]
        for label,index,value in [('magic',0,0),('mode',4,2),('active',5,255),('size',7,255),('ego',9,1),('padding',264,1)]:
            data=bytearray(modern_bytes);data[len(data)-280+index]=value
            malformed.append((label,bytes(data)))
        malformed.append(('truncated',modern_bytes[:-1]))
        for label,data in malformed:
            bad=root/'saves/cli-game.004'
            bad.write_bytes(gzip.compress(data,mtime=0))
            before=state(c)
            response=c.command('load',slot=4,check=False)
            assert not response['ok'],(label,response)
            after=state(c)
            assert pose(after)==pose(before) and registry(after)==registry(before),(label,before,after)
        report['malformed_disk_saves_rejected']=len(malformed)
        c.close();c=None
        shutil.copyfile(old_save,root/'saves/cli-game.002')
        launch(args.artifacts/'legacy-cold.jsonl')
        c.command('load',slot=2)
        legacy=wait_for(c,lambda s:s['can_save'] and s['inner_loop']==-1)
        assert pose(legacy)==expected_legacy,(pose(legacy),expected_legacy)
        assert registry(legacy)==dict(legacy=True,count=0,slots=[])
        if legacy_state.get('object_locations') is not None:
            assert legacy['object_locations']==legacy_state['object_locations']
        c.command('save',slot=3,description='Upgraded legacy array-order compatibility')
        upgraded=gzip.decompress((root/'saves/cli-game.003').read_bytes())
        assert upgraded[35]==15 and upgraded[-276]==1
        c.close();c=None
        launch(args.artifacts/'legacy-upgraded-cold.jsonl')
        c.command('load',slot=3)
        legacy=wait_for(c,lambda s:s['can_save'] and s['inner_loop']==-1)
        assert pose(legacy)==expected_legacy and registry(legacy)['legacy']
        # Existing save history is unavailable, so compatibility ends only on restart.
        key(c,290);wait_for(c,lambda s:s['inner_loop']==6);key(c,13,13)
        restarted=wait_for(c,lambda s:s['room']==1 and s['can_save'] and s['v1_variables'][13]==0 and s['v1_variables'][15]==0)
        assert not registry(restarted)['legacy']
        assert (ego(restarted)['x'],ego(restarted)['y'])==(live['after_restart']['ego']['x'],live['after_restart']['ego']['y'])
        assert registry(restarted)==dict(legacy=False,count=expected_live['active_count'],slots=expected_slots)
        report['legacy_cold_restore']=dict(pose=expected_legacy,upgraded_version=15,compatibility_preserved=True,
            original_source_unchanged=hashlib.sha256(old_save.read_bytes()).hexdigest()==old_hash,
            restart_registration=registry(restarted))
        assert report['legacy_cold_restore']['original_source_unchanged']
        c.close();c=None
        report['result']='PASS'
    except BaseException as error:
        report['error']=str(error)
        if c:c.abort()
        raise
    finally:
        (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print('PASS: original-derived retained-tail lifecycle, version15 cold restore/corruption guards, real version12 compatibility and restart')

if __name__=='__main__':
    main()
