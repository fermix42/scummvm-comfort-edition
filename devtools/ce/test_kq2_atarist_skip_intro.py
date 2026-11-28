#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native Enter-to-skip regression, target independently captured from original."""
import argparse
import hashlib
import json
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import ready, key, wait_for, ego
from audit_agi_atarist import IDENTITY


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('exe','extra','game','artifacts','original-report'):
        ap.add_argument('--'+name,type=Path,required=True)
    args=ap.parse_args()
    original=json.loads(args.original_report.read_text(encoding='utf-8'))
    assert original['original_interpreter_sha256']==IDENTITY and original['intro_skipped']
    for marker in ('INVALID.txt','INCOMPLETE.txt'):
        assert not (args.original_report.parent/marker).exists()
    assert original['result']=='PASS' and original['source_disks_unchanged']
    target=original['beach_before_move']
    assert target['variables'][13]==target['restart_flag']==0
    args.artifacts.mkdir(parents=True,exist_ok=False)
    c=Client(args.exe.resolve(),args.artifacts/'run',args.extra.resolve())
    report=dict(result='INCOMPLETE',ce_executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        original_report_sha256=hashlib.sha256(args.original_report.read_bytes()).hexdigest())
    try:
        c.launch(args.game.resolve(),'atari','kq2','agi')
        report['before']=ready(c)
        key(c,13,13)
        report['after']=wait_for(c,lambda s:s['room']==target['room'] and s['inner_loop']==-1 and
            s['v1_variables'][13]==0 and s['v1_variables'][15]==0)
        assert (ego(report['after'])['x'],ego(report['after'])['y'])==(target['ego']['x'],target['ego']['y'])
        c.close()
        report['result']='PASS'
    except BaseException as error:
        report['result']='FAIL'
        report['error']=str(error)
        c.abort()
        raise
    finally:
        (args.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print('PASS: Enter skips intro and settled beach pose matches original100,100')

if __name__=='__main__':
    main()
