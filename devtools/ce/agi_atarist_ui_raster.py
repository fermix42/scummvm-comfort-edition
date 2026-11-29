#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare fixed preview and console regions in original/native settled UI captures."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from PIL import Image
from audit_agi_atarist import IDENTITY


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('interpreter', 'original-ui', 'native-ui', 'artifacts'):
        ap.add_argument('--'+name, type=Path, required=True)
    a = ap.parse_args()
    prg = a.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    original = json.loads((a.original_ui/'summary.json').read_text())
    native = json.loads((a.native_ui/'summary.json').read_text())
    assert original['result'] == native['result'] == 'PASS'
    assert original['source_disks_unchanged']
    assert original['original_interpreter_sha256'] == IDENTITY
    assert 'three unchanged60VBL' in ' '.join(original['limitations'])
    phase = next(row for row in original['ui_phases'] if row['phase']=='sword-preview')
    paths = [Path(phase['screenshot']), Path(native['screenshot'])]
    pictures = [Image.open(p).convert('RGB') for p in paths]
    assert all(p.width == 640 and p.height in (400,480) for p in pictures)
    palette = [[((word >> shift)&7)*255//7 for shift in (8,4,0)] for word in struct.unpack_from('>16H', prg, 28+0x8d76)]
    maps = []
    for pic in pictures:
        colors = pic.getcolors(100000)
        assert colors is not None
        maps.append({color:min(range(16), key=lambda n:sum((palette[n][ch]-color[ch])**2 for ch in range(3))) for _,color in colors})
    results = []
    for name, region in [('panel',(128,118,188,168)), ('console',(0,168,320,200))]:
        differences=[]
        for y in range(region[1],region[3]):
            for x in range(region[0],region[2]):
                values = [mapping[pic.getpixel((x*2+1,int((y+.5)*pic.height/200)))] for pic,mapping in zip(pictures,maps)]
                if values[0] != values[1]: differences.append([x,y,*values])
        results.append(dict(region=name,pixels=(region[2]-region[0])*(region[3]-region[1]), mismatches=len(differences),first_differences=differences[:10]))
    failed=any(row['mismatches'] for row in results)
    report=dict(result='MISMATCH' if failed else 'PASS',regions=results,exe_sha256=native['exe_sha256'],
        original_interpreter_sha256=IDENTITY,images=[dict(path=str(p),sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in paths],
        limitations=['Actual original physical TOS console and native authored viewer;fixed30x50 panel and full320x32 console regions',
            'Fixed pixel-center aspect and palette-index normalization;not hardware RGB or whole-scene/actor equality',
            'Original console must settle before capture;partial character output is excluded'])
    a.artifacts.mkdir(parents=True,exist_ok=False)
    (a.artifacts/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report['result'],[(row['region'],row['pixels'],row['mismatches']) for row in results])
    if failed: raise SystemExit(1)


if __name__=='__main__': main()
