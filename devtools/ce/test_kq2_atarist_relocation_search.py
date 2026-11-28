#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compiled long-search order/termination probe with an owned-process timeout."""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','game','extra','artifacts','original'):ap.add_argument('--'+n,type=Path,required=True)
    ap.add_argument('--check-safe-host',action='store_true');a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['original_interpreter_sha256']==IDENTITY
    assert not any((a.original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
    results=[];c=None
    try:
        c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for index in (0,1,2,3,6,4,5):
            want=original['records'][index]
            try:
                got=c.command('agi_fixtures',cases=[dict(kind='relocation_search',resource=index)],timeout=5)['results'][0]
                position=[got['x'],got['y']]
                result=dict(index=index,original=want,compiled=got,original_return_equivalent=position==want['position'] if want['returned'] else None,compiled_terminated=True)
            except TimeoutError:
                result=dict(index=index,original=want,compiled_terminated=False,owned_process_aborted=True)
                c.abort();c=None
            results.append(result)
            if c is None:break
        if a.check_safe_host:
            far=next(r for r in results if r['index']==4)
            blocked=next(r for r in results if r['index']==5)
            assert far['compiled_terminated'] and [far['compiled']['x'],far['compiled']['y']]==[158,167],far
            assert blocked['compiled_terminated'],blocked
            got=blocked['compiled']
            assert {k:got[k] for k in ('x','y','previous_x','previous_y','direction','flags','water','trigger')}==dict(x=0,y=37,previous_x=0,previous_y=37,direction=0,flags=0x4005,water=17,trigger=23),got
        if c:c.close();c=None
    except BaseException:
        if c:c.abort()
        raise
    failed=[r for r in results if not r['compiled_terminated'] or r.get('original_return_equivalent') is False]
    report=dict(result='MISMATCH' if failed else 'PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_report_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),results=results,limitations=['Single-pixel and paired-pixel scenes, width1/height1,NPC start0,37','Original censored searches do not define a final position; safe host termination is independently required'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],[(r['index'],r.get('original_return_equivalent'),r['compiled_terminated'],r.get('compiled',{}).get('x'),r.get('compiled',{}).get('y')) for r in results])
    if failed:raise SystemExit(1)
if __name__=='__main__':main()
