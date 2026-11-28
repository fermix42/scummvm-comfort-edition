#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compiled safe host priority bounds, with independent original predicate data.
Baseline fixed-priority canary allocation contains every probed address.
Automatic unsafe cases are enabled only after the host guard is implemented.
"""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','game','extra','artifacts','original'):ap.add_argument('--'+n,type=Path,required=True)
    ap.add_argument('--check-automatic',action='store_true');ap.add_argument('--baseline-safe-subset',action='store_true');a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['original_interpreter_sha256']==IDENTITY
    assert len(original['results'])==20 and sum(r['out_of_bounds_reads'] for r in original['results'])==8
    selected=[(i,r) for i,r in enumerate(original['results']) if (r['fixed'] or a.check_automatic) and not(a.baseline_safe_subset and i//2 in (4,5))]
    expected=[r for i,r in selected]
    cases=[dict(kind='geometry_safety',resource=i//2,value=int(not r['fixed'])) for i,r in selected]
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        actual=c.command('agi_fixtures',cases=cases)['results'];c.close()
    except BaseException:c.abort();raise
    assert len(actual)==len(expected)==len(cases)
    comparisons=[]
    for case,want,got in zip(cases,expected,actual):
        safe=want['x']>=0 and want['y']>=0 and want['y']<168 and want['x']+want['width']<=160
        comparisons.append(dict(input=case,geometry={k:want[k] for k in ('x','y','width','height','fixed')},original_position_valid=want['original_position_valid'],original_out_of_bounds_reads=want['out_of_bounds_reads'],expected_host_priority_valid=safe,ce=got,equal=got['position_valid']==want['original_position_valid'] and got['priority_valid']==safe))
    failed=[r for r in comparisons if not r['equal']]
    report=dict(result='MISMATCH' if failed else 'PASS',exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),cases=len(cases),mismatches=len(failed),comparisons=comparisons,limitations=['Safe host bounds are intentional; out-of-plane original memory is not emulated','Fixed synthetic priority4 plane and canary padding; renderer clipping separate'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(cases),len(failed))
    if failed:print(failed[0]);raise SystemExit(1)
if __name__=='__main__':main()
