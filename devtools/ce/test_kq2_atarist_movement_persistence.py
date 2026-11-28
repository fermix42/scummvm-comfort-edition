#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original-derived ST movement globals, real cold restores and malformed saves.
Only this test's owned disposable manual saves are written.
"""
import argparse,gzip,hashlib,json,shutil
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game,state,wait_for,ego

def movement(s): return dict(direction=s['st_input_direction'],active=int(s['st_block'][0]),rectangle=s['st_block'][1:])
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','game','extra','artifacts','original','legacy13'):ap.add_argument('--'+n,type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['original_interpreter_sha256']==IDENTITY
    expected=original['movement_after'];assert expected==original['movement_before']
    root=(a.artifacts/'run').resolve();c=None
    report=dict(result='INCOMPLETE',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest())
    def launch():
        nonlocal c
        c=Client(a.exe.resolve(),root,a.extra.resolve());c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        return wait_for(c,lambda s:s['can_save'])
    try:
        launch();before=movement(state(c))
        result=c.command('agi_fixtures',cases=[dict(kind='movement_persistence')])['results'][0]
        assert result['corruptions_rejected']==20 and movement(state(c))==before,result
        c.close();c=None
        save=root/'saves/cli-game.003';raw=gzip.decompress(save.read_bytes())
        assert raw[35]==14 and raw[-14:-10]==b'STM1' and raw[-279:-275]==b'STO1'
        launch();c.command('load',slot=3);loaded=state(c)
        assert movement(loaded)==expected,(movement(loaded),expected)
        report['cold_restore']=movement(loaded);report['memory_corruptions_rejected']=20
        # Keep the live world paused between API commands. Reject each malformed
        # extension before touching objects, published variables, registry or globals.
        malformed=[]
        for label,offset,value in [('movement-magic',-14,0),('direction',-10,9),('active',-9,2),('registry-magic',-279,0)]:
            data=bytearray(raw);data[offset]=value;malformed.append((label,bytes(data)))
        for length in (1,2,8,13,14):malformed.append(('truncate-'+str(length),raw[:-length]))
        malformed.append(('trailing',raw+bytes(1)))
        for label,data in malformed:
            bad=root/'saves/cli-game.004';assert bad.resolve().is_relative_to(root)
            bad.write_bytes(gzip.compress(data,mtime=0))
            result=c.command('agi_fixtures',cases=[dict(kind='movement_reject_load')])['results'][0]
            assert result['rejected'] and result['unchanged'],(label,result)
        report['disk_corruptions_rejected']=len(malformed)
        c.close();c=None
        legacy=a.legacy13.read_bytes();old=gzip.decompress(legacy);assert old[35]==13 and old[-265:-261]==b'STO1'
        shutil.copyfile(a.legacy13,root/'saves/cli-game.005')
        launch();c.command('load',slot=5);loaded=state(c)
        expected_latch=loaded['v1_variables'][12] if loaded['v1_variables'][12]<=8 else 0
        assert loaded['st_input_direction']==expected_latch and loaded['st_block']==[0,0,0,0,0]
        assert loaded['st_registration_slots']==list(old[-256:])[:int.from_bytes(old[-258:-256],'big')]
        c.command('save',slot=6,description='Genuine13 upgraded14 compatibility');c.close();c=None
        launch();c.command('load',slot=6);upgraded=state(c)
        assert upgraded['st_registration_slots']==loaded['st_registration_slots'] and movement(upgraded)==movement(loaded)
        assert a.legacy13.read_bytes()==legacy
        report['genuine13_compatibility']=dict(source_sha256=hashlib.sha256(legacy).hexdigest(),upgraded_version=14,source_unchanged=True)
        c.close();c=None;report['result']='PASS'
    except BaseException as error:
        report['error']=str(error)
        if c:c.abort()
        raise
    finally:(a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS: original movement globals,14 cold restore,20 memory/10 disk guards and genuine13 compatibility')
if __name__=='__main__':main()
