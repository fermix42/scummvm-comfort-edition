#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bounded original temporary-static identity dependence audit, not CE emulation."""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from agi_atarist_frames_differential import capture


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--interpreter',type=Path,required=True);ap.add_argument('--artifacts',type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    case=dict(kind='movement_scheduler',seed=0x1234,resource=0,value=0,value2=0,old_count=1,flags=1,ego=1,word_count=6)
    rows=[]
    for identity in (0,1,65535):
        observations=[];got=capture(prg,[case],identity,observations)[0]
        assert len(observations)==2 and all(not x['writes'] and x['collision_reads'] and set(x['collision_reads'])=={identity} for x in observations),observations
        rows.append(dict(identity=identity,observations=observations,trace=got['trace']))
    assert rows[0]['trace']!=rows[2]['trace'] and rows[1]['trace']!=rows[2]['trace']
    report=dict(result='PASS',original_interpreter_sha256=IDENTITY,case=case,results=rows,interpretation='Original10b8 local object identity word is read by1da6 collision without being written during the helper; alias IDs0/1 change output. Native temporary ID-1 is deterministic and never aliases a game actor.',limitations=['Three fixed caller-stack identity seeds and two actual static calls in one eight-frame scenario; injected input word is explicit, not an original helper stub','No attempt to reproduce arbitrary caller-memory history; original unseeded full-frame mismatch retained separately','This establishes why native non-alias temporary identity is a safe host difference; non-alias full32-case comparison is separate'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS: original temporary identity read without writes;0/1/non-alias65535 produce distinct complete-frame results')


if __name__=='__main__':main()
