#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay the owner's beach22 autosave through swimming into ocean room15."""
import argparse,hashlib,json,shutil
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game,state,say,key,wait_for,ego

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','save','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--expect-crash',action='store_true');a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());c.close()
    shutil.copy2(a.save,a.artifacts/'run/saves/cli-game.002') # Owned root preflight precedes import.
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve(),transcript=a.artifacts/'replay.jsonl')
    report=dict(exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),save_sha256=hashlib.sha256(a.save.read_bytes()).hexdigest())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c);wait_for(c,lambda s:s['can_load']);c.command('load',slot=2)
        s=wait_for(c,lambda s:s['can_save']);assert s['room']==22 and (ego(s)['x'],ego(s)['y'])==(95,107)
        report['restored']=s
        key(c,276);wait_for(c,lambda s:bool(s['v1_variables'][4]),seconds=20);key(c,276)
        say(c,'swim');key(c,273)
        transition=wait_for(c,lambda s:s['room']==15 and not s['v1_variables'][13],seconds=30)
        report['transition']=transition;key(c,273)
        last=wait_for(c,lambda s:s['cycles_completed']>=transition['cycles_completed']+90,seconds=20)
        assert last['room']==15 and not last['v1_variables'][15]
        dormant=next(o for o in last['objects'] if o['id']==28)
        assert not(dormant['flags']&1) and dormant['view'] not in last['st_loaded_views']
        assert 28 not in last['st_registration_slots'][:last['st_registration_count']]
        report.update(after=last,dormant_object=dormant)
        key(c,274)
        shore=wait_for(c,lambda s:s['room']==22 and not s['v1_variables'][13],seconds=30);key(c,274)
        shore=wait_for(c,lambda s:s['can_save'])
        wave=next(o for o in shore['objects'] if o['id']==28)
        assert wave['flags']&1 and wave['view']==62 and 62 in shore['st_loaded_views']
        report.update(result='PASS',shore_return=shore);c.close()
    except BaseException as e:
        c.abort()
        if not a.expect_crash or 'setCel() called on screen object 28' not in str(e):raise
        report.update(result='REPRODUCED',error=str(e))
    if a.expect_crash:assert report['result']=='REPRODUCED'
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],'beach22/swim/ocean15',flush=True)

if __name__=='__main__':main()
