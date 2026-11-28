#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare every original CPU picture plane with the compiled CE decoder.

Original planes/report come from audit_agi_atarist.py --pictures-dir. Resource
bytes and decoded planes stay in private artifacts; no game asset is embedded.
This is decoder/clear equivalence, not sprite, overlay or display qualification.
"""
import argparse
import hashlib
import json
from pathlib import Path

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'original-report', 'original-planes', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    report = json.loads(args.original_report.read_text())
    assert report['interpreter_sha256'] == IDENTITY
    resources = report['original_picture_renders']['pictures']
    assert len(resources) == 101
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    comparisons, first, total, mismatches = [], None, 0, 0
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        for resource in resources:
            nr = resource['resource']
            actual = c.command('agi_fixtures', cases=[{'kind': 'picture', 'resource': nr}])['results'][0]
            for plane in ('visual', 'priority'):
                expected = (args.original_planes / f'{nr:03}.{plane}').read_bytes()
                assert len(expected) == 160 * 168
                assert hashlib.sha256(expected).hexdigest() == resource[plane + '_sha256']
                got = bytes.fromhex(actual[plane])
                assert len(got) == len(expected)
                (args.artifacts / f'{nr:03}.{plane}').write_bytes(got)
                indices = [i for i, (a, b) in enumerate(zip(expected, got)) if a != b]
                details = [{'x': i % 160, 'y': i // 160, 'original': expected[i], 'ce': got[i]}
                           for i in indices[:64]]
                entry = {'resource': nr, 'plane': plane, 'pixels': len(expected),
                         'mismatches': len(indices), 'first_differences': details,
                         'original_sha256': hashlib.sha256(expected).hexdigest(),
                         'ce_sha256': hashlib.sha256(got).hexdigest()}
                comparisons.append(entry)
                if indices and first is None:
                    first = {'resource': nr, 'plane': plane, **details[0]}
                mismatches += len(indices)
                total += len(expected)
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    result = {'result': 'MISMATCH' if mismatches else 'PASS', 'resources': len(resources),
              'planes': len(comparisons), 'pixels': total, 'mismatches': mismatches,
              'first_divergence': first, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'original_report_sha256': hashlib.sha256(args.original_report.read_bytes()).hexdigest(),
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'game_sha256': {f'kq2st{i}.img': hashlib.sha256((args.game / f'kq2st{i}.img').read_bytes()).hexdigest()
                              for i in (1, 2)},
              'method': 'Original M68000 internal decoder versus compiled production CE buffer decoder, exact palette indices',
              'limitations': ['Clear-and-draw pictures only; not overlays, sprites, transitions or host RGB output',
                              'Original CPU render uses caller-frame scratch and known row pointers; no OS/display execution']}
    (args.artifacts / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({k: result[k] for k in ('result', 'resources', 'planes', 'pixels', 'mismatches', 'first_divergence')}))
    if mismatches:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
