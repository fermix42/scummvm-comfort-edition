#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""AGI original/API saves, restores and periodic autosaves retain Play Sessions."""
import argparse,hashlib,json,time
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game,save,say,key,wait_for

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--expect-missing',action='store_true');a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    root=a.artifacts/'run';c=Client(a.exe.resolve(),root,a.extra.resolve())
    (root/'profile.ini').write_text('[scummvm]\noriginalsaveload=true\nautosave_period=0\nconfirm_exit=false\nenable_unsupported_game_warning=false\n[cli-game]\nengineid=agi\ngameid=kq2\nplatform=atari\ncheck_gamedata=false\nce_playthrough_tracking=true\npath='+str(a.game.resolve())+'\n')
    def owner(slot):return json.loads((root/'saves'/f'cli-game.{slot:03}.ce-achievements.json').read_text())['client_playthrough_id']
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        wait_for(c,lambda s:s['can_save'] and s['can_load'])
        sa=c.command('session_create',title='Session A')['session']
        save(c,'Original A');c.command('save',slot=2,description='API A')
        if a.expect_missing:
            assert not (root/'saves/cli-game.001.ce-achievements.json').exists()
            assert not (root/'saves/cli-game.002.ce-achievements.json').exists()
            c.close();report=dict(result='REPRODUCED',missing=['original','API'])
        else:
            assert owner(1)==owner(2)==sa
            listed={s['chooser_slot']:s['session'] for s in c.command('saves')['saves']}
            assert listed[1]==listed[2]==sa
            sb=c.command('session_create',title='Session B')['session'];assert sa!=sb
            c.command('save',slot=3,description='API B');assert owner(3)==sb
            c.command('load',slot=2);assert c.command('status')['session']==sa
            c.command('session_select',session=sb)
            say(c,'restore game');wait_for(c,lambda s:s['inner_loop']==5)
            for _ in range(4):key(c,273) # Clamp to first saved entry: slot1,A.
            key(c,13,13);wait_for(c,lambda s:s['inner_loop']==6);key(c,13,13)
            wait_for(c,lambda s:s['inner_loop']==-1 and s['can_save'])
            assert c.command('status')['session']==sa
            c.command('save',slot=4,description='After original restore');assert owner(4)==sa
            assert not c.command('save',slot=0,description='Reserved',check=False)['ok']
            # A legacy save without ownership correctly clears active tracking.
            legacy=root/'saves/cli-game.004.ce-achievements.json'
            legacy.rename(a.artifacts/'legacy-sidecar.json')
            c.command('load',slot=4);assert not c.command('status')['session']
            c.command('session_select',session=sb);c.close()
            profile=root/'profile.ini';s=profile.read_text();assert 'autosave_period=0' in s
            profile.write_text(s.replace('autosave_period=0','autosave_period=2'))
            c=Client(a.exe.resolve(),root,a.extra.resolve(),transcript=a.artifacts/'autosave.jsonl')
            c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
            c.command('session_select',session=sb)
            deadline=time.monotonic()+8
            while time.monotonic()<deadline:
                path=root/'saves/cli-game.000.ce-achievements.json'
                if path.exists() and owner(0)==sb:break
                time.sleep(.1)
            else:raise AssertionError('Periodic autosave missing session ownership')
            c.close();report=dict(result='PASS',original_save=True,api_save=True,api_restore=True,original_restore=True,legacy_load_clears_session=True,periodic_autosave=True,reserved_slot_rejected=True)
    except BaseException:c.abort();raise
    report['exe_sha256']=hashlib.sha256(a.exe.read_bytes()).hexdigest()
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))

if __name__=='__main__':main()
