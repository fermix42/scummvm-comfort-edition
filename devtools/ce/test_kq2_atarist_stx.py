#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Direct STX startup and fingerprint/container rejection using native CE.

Requires private original STX assets. Never modifies source files. Malformed
copies live only beneath a new validation artifact directory.
"""
import argparse,hashlib,json,shutil,time
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game,wait_for,say
from extract_kq2_atarist import decode_stx,init_resource,resource

NAMES=[f"King's_Quest_II_-_Romancing_the_Throne_({c}).stx" for c in 'AB']
HASHES=['607e0d70aa69d399e405336ca1d757c35fdc0880cb96b1f223400d74b9f8c709','9a57928bed1ae2e22a8c2978e3340405d860331898c5170c5591ae7c2d6c9f91']
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','extra','game','artifacts'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();a.artifacts.mkdir(parents=True,exist_ok=False)
    before={p.name:digest(p) for p in a.game.iterdir() if p.is_file()}
    assert [before[n] for n in NAMES]==HASHES and sorted(before)==sorted(NAMES)
    c=Client(a.exe.resolve(),a.artifacts/'positive',a.extra.resolve())
    try:
        c.launch(a.game.resolve(),'atari','kq2','agi');enter_game(c);wait_for(c,lambda s:s['can_save'] and s['can_load'])
        session=c.command('session_create',title='STX session')['session'];c.command('save',slot=1,description='STX original disks')
        assert c.command('saves')['saves'][0]['session']==session
        say(c,'look');wait_for(c,lambda s:s['last_print']=='You see nothing special.')
        c.command('load',slot=1);assert c.command('status')['session']==session;c.close()
    except BaseException:c.abort();raise
    assert before=={p.name:digest(p) for p in a.game.iterdir() if p.is_file()}
    # A parseable but unrecognized third disk must not override the matched
    # pair merely because its filename sorts first. Break its global logic's
    # first opcode while preserving its valid disk/container directory layout.
    mixed=a.artifacts/'mixed';mixed.mkdir()
    for name in NAMES:shutil.copy2(a.game/name,mixed/name)
    foreign=bytearray((a.game/NAMES[0]).read_bytes());raw,_=decode_stx(foreign)
    x,y,z=init_resource(raw,3,True)[:3];assert x>>6 in (0,1)
    offset=(((x&63)*2+((y>>1)&1))*9+(y>>2)-1)*512+((y&1)<<8)+z+7
    pos=16
    for _ in range(80):
        if foreign[pos+14]==offset//4608:break
        pos+=int.from_bytes(foreign[pos:pos+4],'little')
    else:raise AssertionError('Original logic track missing')
    container=pos+16+offset%4608;assert foreign[container]==raw[offset] and foreign[container]!=0
    foreign[container]=0
    (mixed/'000-unfingerprinted.stx').write_bytes(foreign)
    c=Client(a.exe.resolve(),a.artifacts/'mixed-run',a.extra.resolve())
    try:
        c.launch(mixed.resolve(),'atari','kq2','agi');enter_game(c)
        body=c.command('agi_fixtures',cases=[dict(kind='resource_body',resource=0,value=0)])['results'][0]['bytes']
        assert bytes.fromhex(body)==resource(raw,offset-7,True)
        c.close()
    except BaseException:c.abort();raise
    negative=[]
    for mode in ('missing_b','wrong_fingerprint','bad_later_track','bad_later_track_b'):
        out=a.artifacts/mode;game=out/'game';game.mkdir(parents=True)
        for name in NAMES:
            if mode=='missing_b' and name==NAMES[1]:continue
            data=bytearray((a.game/name).read_bytes())
            if name==NAMES[0]:
                if mode=='wrong_fingerprint':data[11]^=1
                if mode=='bad_later_track':data[16+2*4624+4]=1 # Fuzzy flag beyond fingerprint window.
            if name==NAMES[1] and mode=='bad_later_track_b':data[16+2*4624+4]=1
            (game/name).write_bytes(data)
        c=Client(a.exe.resolve(),out/'run',a.extra.resolve());response=None;error=''
        expected='disk two not found' if mode=='bad_later_track_b' else 'disk one not found' if mode=='bad_later_track' else "Couldn't identify game"
        try:
            response=c.command('launch',path=str(game.resolve()),platform='atari',game='kq2',engine='agi',check=False,timeout=3)
            # Launch acknowledgement precedes engine initialization. Wait for
            # its loader rejection rather than racing that acknowledgement.
            deadline=time.monotonic()+5
            while time.monotonic()<deadline:
                if expected in (out/'run-stderr.log').read_text(encoding='utf8',errors='replace'):break
                time.sleep(.1)
        except (TimeoutError,EOFError,RuntimeError) as exc:error=str(exc)
        finally:c.abort()
        log=(out/'run-stderr.log').read_text(encoding='utf8',errors='replace')
        assert expected in log,(mode,response,error,log[-1000:])
        negative.append(dict(case=mode,rejected=True,diagnostic=expected,protocol_result=response,protocol_error=error))
    report=dict(result='PASS',exe_sha256=digest(a.exe),source_sha256=before,source_unchanged=True,generated_images=False,positive='STX-only startup,parser,tracked save/load',extra_unfingerprinted_disk_ignored=True,negative=negative,limitations=['Original canonical filenames and two container fingerprints required','Only audited sector-only Pasti3 layout;not general fuzzy/protection emulation','Rejection logs are authoritative;legacy native launch protocol can time out when detection fails,then the owned test process is terminated'])
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS direct STX and',len(negative),'rejection cases')

if __name__=='__main__':main()
