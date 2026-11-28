#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original loaded/decrypted logic bytes and native cold/cache/reload."""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','artifacts','original'):ap.add_argument('--'+n,type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False);original=json.loads(a.original.read_text())
    assert original['result']=='PASS' and original['original_interpreter_sha256']==IDENTITY
    assert not any((a.original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
    assert [hashlib.sha256((a.game/f'kq2st{i}.img').read_bytes()).hexdigest() for i in (1,2)]==original['disk_sha256']
    c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve());rows=[]
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        before=c.command('inspect')['adapter']
        for resource in original['results']:
            want=resource['decoded'];nr=resource['resource']
            got=c.command('agi_fixtures',cases=[dict(kind='logic_decode',resource=nr)])['results'][0]
            for phase in got['phases']:
                body=bytes.fromhex(phase.pop('bytes'));phase['sha256']=hashlib.sha256(body).hexdigest()
                assert len(body)==phase['length']
            equal=got['unload_cleared'] and all(phase['ip']==2 and all(phase[k]==v for k,v in want.items() if k!='resource') for phase in got['phases'])
            rows.append(dict(resource=nr,original=want,ce=got,equal=equal))
        after=c.command('inspect')['adapter']
        restored={k:before[k]==after[k] for k in ('room','v1_logics','st_loaded_views','st_registration_slots')}
        assert all(restored.values()),restored
        c.close()
    except BaseException:c.abort();raise
    failures=[x for x in rows if not x['equal']];report=dict(result='MISMATCH' if failures else 'PASS',resources=len(rows),decoded_phases=len(rows)*3,mismatches=len(failures),gameplay_context_restored=restored,results=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_capture_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),limitations=original['limitations']+['Native production loadResource/decodeLogic/unloadResource on backed resource entries; original fresh-load output compares cold,cached,reloaded bytes/count/code length','Cached load resets native cIP to2 and does not decrypt twice; native unload clears ownership; host cache allocation differs from original arena','No script execution or cross-resource scheduler/cache eviction/room reset claim'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(rows),'resources',len(failures),'mismatches')
    if failures:print(failures[0]);raise SystemExit(1)


if __name__=='__main__':main()
