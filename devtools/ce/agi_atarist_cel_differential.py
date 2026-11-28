#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare all original ST cel blits with actual compiled decoding and drawing."""
import argparse
import hashlib
import json
from pathlib import Path

from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'original', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    planes = args.artifacts / 'planes'
    planes.mkdir()
    original = json.loads((args.original / 'summary.json').read_text())
    assert original['original_interpreter_sha256'] == IDENTITY
    assert original['disk_sha256'] == [hashlib.sha256((args.game / f'kq2st{n}.img').read_bytes()).hexdigest() for n in (1, 2)]
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    comparisons, metadata = [], []
    cel_count = 0
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for view in original['views']:
            result = client.command('agi_fixtures', cases=[{'kind': 'cels', 'resource': view['resource']}])['results'][0]
            meta = {'resource': view['resource'],
                    'original': {key: view[key] for key in ('step', 'cycle')},
                    'ce': {key: result[key] for key in ('step', 'cycle')}}
            meta['equal'] = meta['original'] == meta['ce']
            metadata.append(meta)
            assert len(view['loops']) == len(result['loops']), (view['resource'], 'loop count')
            for loop, got_loop in zip(view['loops'], result['loops']):
                assert loop['loop'] == got_loop['loop'] and len(loop['cels']) == len(got_loop['cels'])
                for cel, got_cel in zip(loop['cels'], got_loop['cels']):
                    cel_count += 1
                    assert all(cel[key] == got_cel[key] for key in ('cel', 'width', 'height'))
                    assert len(got_cel['backgrounds']) == 2
                    for background, got_bg in zip(cel['backgrounds'], got_cel['backgrounds']):
                        assert background['background'] == got_bg['background']
                        for plane in ('visual', 'priority'):
                            filename = background['prefix'] + '.' + plane
                            expected = (args.original / filename).read_bytes()
                            assert hashlib.sha256(expected).hexdigest() == background[plane + '_sha256']
                            actual = bytes.fromhex(got_bg[plane])
                            (planes / filename).write_bytes(actual)
                            assert len(actual) == len(expected) == cel['width'] * cel['height']
                            diff = [i for i, (a, b) in enumerate(zip(expected, actual)) if a != b]
                            comparisons.append({'resource': view['resource'], 'loop': loop['loop'], 'cel': cel['cel'],
                                                'background': background['background'], 'plane': plane,
                                                'pixels': len(expected), 'mismatches': len(diff), 'first_indices': diff[:16],
                                                'original_sha256': hashlib.sha256(expected).hexdigest(),
                                                'ce_sha256': hashlib.sha256(actual).hexdigest()})
        client.close()
    except BaseException as error:
        (args.artifacts / 'failure.json').write_text(json.dumps(
            {'result': 'FAIL', 'error': str(error), 'resource': view['resource'] if 'view' in locals() else None,
             'comparisons': comparisons, 'metadata': metadata}, indent=2) + '\n')
        client.abort()
        raise
    failures = [c for c in comparisons if c['mismatches']]
    meta_failures = [m for m in metadata if not m['equal']]
    report = {'result': 'MISMATCH' if failures or meta_failures else 'PASS',
              'views': len(metadata), 'cels': cel_count, 'plane_crops': len(comparisons),
              'pixels': sum(c['pixels'] for c in comparisons), 'mismatches': sum(c['mismatches'] for c in comparisons),
              'metadata_mismatches': len(meta_failures),
              'first_divergence': failures[0] if failures else meta_failures[0] if meta_failures else None,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'original_interpreter_sha256': IDENTITY, 'comparisons': comparisons, 'metadata': metadata,
              'limitations': original['limitations'] + ['CE uses actual production decoder and drawCel; private temporary view, no live resource-cache edit',
                                                       'Header step/cycle and loop/cel dimensions compared; setView scheduling state separate']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k not in ('comparisons', 'metadata')}))
    if failures or meta_failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
