#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original full valid logic-resource loading and message decryption corpus."""
import argparse,hashlib,json
from pathlib import Path
from audit_agi_atarist import IDENTITY,init_resource
from agi_atarist_resource_oracle import capture


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for n in ('interpreter','game','artifacts','raw_original'):ap.add_argument('--'+n.replace('_','-'),type=Path,required=True)
    a=ap.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    prg=a.interpreter.read_bytes();assert hashlib.sha256(prg).hexdigest()==IDENTITY
    disks=[(a.game/f'kq2st{i}.img').read_bytes() for i in (1,2)]
    raw=json.loads(a.raw_original.read_text());assert raw['result']=='PASS' and raw['original_interpreter_sha256']==IDENTITY
    assert raw['disk_sha256']==[hashlib.sha256(x).hexdigest() for x in disks]
    directory=init_resource(disks[0],3,True);rows=[]
    for resource in raw['results']:
        if resource['kind']!='logic':continue
        nr=resource['resource'];got=capture(prg,disks,directory[nr*3:nr*3+3],nr)
        assert got['length']==resource['length'] and got['sha256']==resource['sha256']
        rows.append(dict(resource=nr,**got))
    report=dict(result='PASS',original_interpreter_sha256=IDENTITY,disk_sha256=raw['disk_sha256'],results=rows,limitations=['Actual original3b24 loader,627e directory lookup,59e2/5a4c resource reads,4bca message metadata,214e decryption; no resource/decrypt helper stubs','1762 immutable-sector hardware boundary; protection initialized successful, current volume preselected; hardware/error UI excluded','All123 readable valid logics; dangling98 excluded; one isolated load per resource, no cache ownership/scheduler lifetime claim'])
    (a.artifacts/'original.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS original decoded logics',len(rows))


if __name__=='__main__':main()
