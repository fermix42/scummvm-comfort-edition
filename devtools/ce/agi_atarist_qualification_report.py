#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Bind final native receipts to an executable and current qualification ledgers.

This audits evidence identities; it does not infer execution from mapped source
handlers or rerun a game. Input/output and transcripts remain private artifacts.
"""
import argparse,hashlib,json,subprocess
from pathlib import Path

IDENTITY='7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e'


def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','repo','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--receipt',type=Path,action='append',required=True)
    p.add_argument('--unit-log',type=Path,required=True)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    root=a.repo/'doc/ce-test-cli';ledger=json.loads((root/'AGI-ATARIST-QUALIFICATION.json').read_bytes().decode('utf8','surrogateescape'))
    assert ledger['original_interpreter_sha256']==IDENTITY
    dispatch=json.loads((root/'AGI-ATARIST-DISPATCH-ACCEPTANCE.json').read_text())
    assert dispatch['commands']==87 and dispatch['conditions']==15 and len(dispatch['rows'])==102
    assert len({r['id'] for r in dispatch['rows']})==102
    assert all(r.get('evidence') and not any(s in r['disposition'] for s in ('Unsupported','Blocked','Contradicted')) for r in dispatch['rows'])
    matrices=[]
    for n in range(1,10):
        path=root/f'AGI-ATARIST-WP{n}-ACCEPTANCE.json';m=json.loads(path.read_text());assert m['status']=='Qualified'
        accepted={'Qualified','Qualified within documented target contract',
                  'Qualified with intentional CE difference','Qualified intentional CE integration',
                  'Qualified intentional CE difference','Qualified within native platform contract'}
        assert all(c['status'] in accepted for c in m['contracts'])
        matrices.append(dict(work_package=n,contracts=len(m['contracts']),sha256=digest(path)))
    exe=digest(a.exe);receipts=[]
    for path in a.receipt:
        assert path.name=='summary.json'
        assert not any((path.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
        receipt=json.loads(path.read_text());assert receipt.get('result',receipt.get('status'))=='PASS',str(path)
        identity=receipt.get('exe_sha256',receipt.get('ce_executable_sha256',receipt.get('executable_sha256')))
        if identity is None:
            transcript=path.parent/'run.jsonl'
            first=json.loads(transcript.open().readline());identity=first['exe_sha256']
        assert identity==exe,(str(path),identity,exe)
        receipts.append(dict(name=path.parent.name,sha256=digest(path),executable_sha256=identity))
    log=a.unit_log.read_text(errors='replace')
    assert log.count('(475 tests)')>=2 and log.count('OK!')>=2
    assert '100% tests passed, 0 tests failed out of 4' in log and '100% tests passed, 0 tests failed out of 62' in log
    head=subprocess.check_output(['git','-C',str(a.repo),'rev-parse','HEAD'],text=True).strip()
    status=subprocess.check_output(['git','-C',str(a.repo),'status','--short'],text=True)
    agi_diff=subprocess.check_output(['git','-C',str(a.repo),'diff','HEAD','--','engines/agi'],text=True)
    assert not agi_diff,'Compiled AGI source must be committed before final receipt binding'
    report=dict(schema='ce-agi-atarist-final-evidence/1',result='PASS',original_interpreter_sha256=IDENTITY,executable_sha256=exe,source_commit=head,agi_source_committed=True,workspace_has_other_changes=bool(status.strip()),work_packages=matrices,dispatch_rows=102,receipts=receipts,unit_log_sha256=digest(a.unit_log),unit_results=['475debug','475release','4CE','62Snatcher'],limitations=['Evidence identity/acceptance audit,not new gameplay execution','Executable built from the shared working tree;unrelated local changes preserved;source commit identifies committed AGI implementation,not a pristine whole-tree build','Finite original/compiled qualification,not every historical state or complete game playthrough','Detection remains experimental;owner acceptance/install/release separate'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(receipts),'current-executable receipts,102 dispatch rows,WP1-WP9 matrices')


if __name__=='__main__':main()
