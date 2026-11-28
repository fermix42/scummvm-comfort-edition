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

def movement(s): return dict(direction=s['st_input_direction'],key_direction=s['st_key_direction'],active=int(s['st_block'][0]),rectangle=s['st_block'][1:])
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','game','extra','artifacts','original','legacy13','legacy14'):ap.add_argument('--'+n,type=Path,required=True)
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
        assert result['corruptions_rejected']==22 and movement(state(c))==before,result
        c.close();c=None
        save=root/'saves/cli-game.003';raw=gzip.decompress(save.read_bytes())
        assert raw[35]==15 and raw[-15:-11]==b'STM2' and raw[-280:-276]==b'STO1'
        launch();c.command('load',slot=3);loaded=state(c)
        assert movement(loaded)==expected,(movement(loaded),expected)
        report['cold_restore']=movement(loaded);report['memory_corruptions_rejected']=22
        # Keep the live world paused between API commands. Reject each malformed
        # extension before touching objects, published variables, registry or globals.
        malformed=[]
        for label,offset,value in [('movement-magic',-15,0),('direction',-11,9),('active',-10,2),('key-direction',-1,9),('registry-magic',-280,0)]:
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
        report['genuine13_compatibility']=dict(source_sha256=hashlib.sha256(legacy).hexdigest(),upgraded_version=15,source_unchanged=True)
        c.close();c=None
        legacy14=a.legacy14.read_bytes();old14=gzip.decompress(legacy14)
        assert old14[35]==14 and old14[-14:-10]==b'STM1'
        shutil.copyfile(a.legacy14,root/'saves/cli-game.007')
        launch();c.command('load',slot=7);loaded14=state(c)
        assert loaded14['st_input_direction']==old14[-10] and loaded14['st_key_direction']==old14[-10]
        import struct
        assert loaded14['st_block']==[old14[-9],*struct.unpack('>hhhh',old14[-8:])]
        c.command('save',slot=8,description='Genuine14 upgraded15 compatibility');c.close();c=None
        launch();c.command('load',slot=8);upgraded14=state(c)
        assert movement(upgraded14)==movement(loaded14) and a.legacy14.read_bytes()==legacy14
        report['genuine14_compatibility']=dict(source_sha256=hashlib.sha256(legacy14).hexdigest(),upgraded_version=15,source_unchanged=True,previous_key_fallback='controller latch; old14 did not record independent key history')
        c.close();c=None;report['result']='PASS' 
    except BaseException as error:
        report['error']=str(error)
        if c:c.abort()
        raise
    finally:(a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS: original movement globals,15 cold restore,22 memory/11 disk guards and genuine13/14 compatibility')
if __name__=='__main__':main()
