#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Canary-contained native clipping checks; intentional safe host behavior."""
import argparse
import hashlib
import json
from pathlib import Path
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'game', 'extra', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        results = client.command('agi_fixtures', cases=[
            dict(kind='sprite_geometry', resource=i) for i in range(10)])['results']
        client.close()
    except BaseException:
        client.abort()
        raise
    assert len(results) == 10
    expected_pixels = (4, 4, 2, 0, 2, 2, 0, 2, 0, 0)
    failures = [i for i, result in enumerate(results) if
                result['outside_writes'] or result['pixel_mismatches'] or
                result['painted'] != expected_pixels[i] or
                result['registered'] != (i in (0, 1))]
    report = dict(result='MISMATCH' if failures else 'PASS', cases=10,
                  failed_cases=failures, comparisons=results,
                  exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  limitations=['Safe host clipping, not original unsafe memory equivalence',
                               'Synthetic opaque 2x2 cel, uniform priority4; no control lookup',
                               'Both planes have allocated padding; no out-of-allocation probes'])
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(report['result'], failures)
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
