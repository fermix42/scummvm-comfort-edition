#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare production image loading against original resource assembly bytes."""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','artifacts','original'):ap.add_argument('--'+n,type=Path,required=True)
    ap.add_argument('--reference-game',type=Path,help='Validated raw IMG pair for identity checks when --game contains STX files')
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    original=json.loads(a.original.read_text());assert original['result']=='PASS' and original['original_interpreter_sha256']==IDENTITY
    assert not any((a.original.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
    reference=a.reference_game or a.game
    disks=[(reference/f'kq2st{i}.img').read_bytes() for i in (1,2)];assert [hashlib.sha256(x).hexdigest() for x in disks]==original['disk_sha256']
    rows=[];types=['logic','picture','view','sound'];c=Client(a.exe.resolve(),a.artifacts/'run',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c)
        for want in original['results']:
            got=c.command('agi_fixtures',cases=[dict(kind='resource_body',resource=want['resource'],value=types.index(want['kind']))])['results'][0]
            body=bytes.fromhex(got.pop('bytes'));got['sha256']=hashlib.sha256(body).hexdigest()
            rows.append(dict(kind=want['kind'],resource=want['resource'],original_length=want['length'],original_sha256=want['sha256'],ce=got,equal=len(body)==want['length'] and got['length']==want['length'] and got['sha256']==want['sha256']))
        c.close()
    except BaseException:c.abort();raise
    failures=[x for x in rows if not x['equal']]
    report=dict(result='MISMATCH' if failures else 'PASS',cases=len(rows),mismatches=len(failures),results=rows,exe_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),original_capture_sha256=hashlib.sha256(a.original.read_bytes()).hexdigest(),limitations=original['limitations'][:-1]+['Native actual directory construction and production volume loader; local directory copy, no live decoded cache changes','Known dangling original logic98 excluded; decoded logic/message cache lifecycle and disk errors remain separate'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(report['result'],len(rows),'resources',len(failures),'mismatches')
    if failures:raise SystemExit(1)


if __name__=='__main__':main()
