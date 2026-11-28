#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay previously captured original predicate cases against a compiled CE.

Scalar/component captures are supported; full frames have their own runner.
Original identity and explicit invalid/incomplete markers are checked before use.
"""
import argparse
import hashlib
import json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'game', 'extra', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--original', type=Path, required=True, nargs='+')
    args = parser.parse_args()
    captures = []
    allowed = {'position_valid', 'priority_check', 'fix_position', 'collision',
               'move_step', 'parser', 'distance', 'speed', 'room_entry', 'palette', 'said_vm'}
    for path in args.original:
        assert not any((path.parent / marker).exists() for marker in ('INVALID.txt', 'INCOMPLETE.txt'))
        data = json.loads(path.read_text())
        assert data['original_interpreter_sha256'] == IDENTITY
        if 'inputs' in data:
            assert all(isinstance(value,str) and len(value)<=79 for value in data['inputs'])
            data = dict(data, cases=[dict(kind='parser',input=value) for value in data['inputs']],
                        results=[{k:v for k,v in result.items() if k!='original_message'} for result in data['results']],
                        limitations=['Preserved word spelling/unknown token/state; original_message stream excluded from this parser replay',
                                     data.get('stubbed_boundary','Original boundary not specified')])
        if 'comparisons' in data:
            assert data['result'] == 'PASS' and data['cases'] == len(data['comparisons'])
            assert all(c['equal'] for c in data['comparisons'])
            data = dict(data, cases=[c['input'] for c in data['comparisons']],
                        results=[c['original'] for c in data['comparisons']])
        if 'stubbed_helpers' in data:
            data['limitations'] = data.get('limitations',[]) + ['Original stubbed helpers: '+str(data['stubbed_helpers'])]
        assert len(data['cases']) == len(data['results']) > 0
        assert all(case['kind'] in allowed for case in data['cases'])
        captures.append((path, data))
    args.artifacts.mkdir(parents=True, exist_ok=False)
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    reports = []
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for path, data in captures:
            actual = []
            for start in range(0, len(data['cases']), 128):
                actual.extend(client.command('agi_fixtures', cases=data['cases'][start:start+128])['results'])
            assert len(actual) == len(data['results'])
            failures = [dict(index=i, input=data['cases'][i], original=want, ce=got)
                        for i, (want, got) in enumerate(zip(data['results'], actual))
                        if any(got[k] != value for k, value in want.items())]
            reports.append(dict(original=str(path.resolve()), original_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                                cases=len(actual), mismatches=len(failures), first_divergence=failures[:1],
                                source_limitations=data.get('limitations', [])))
            print(path.parent.name, len(actual), len(failures), flush=True)
        client.close()
    except BaseException:
        client.abort()
        raise
    failed = any(report['mismatches'] for report in reports)
    report = dict(result='MISMATCH' if failed else 'PASS', captures=reports,
                  exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  original_interpreter_sha256=IDENTITY,
                  limitations=['Reuses original captured scalar outputs; preserves each original capture scope and stub limitations'])
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
