#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare original RNG captures with actual compiled CE fixed fixtures.

Expectations are captured M68000 execution, never a Python CE source model.
The fixed endpoint runs 512 original V1 random commands per controlled seed.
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
    for name in ('exe', 'extra', 'game', 'original', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--script-only', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    original = json.loads(args.original.read_text())
    assert original['original_interpreter_sha256'] == IDENTITY
    cases, requests = [], []
    for case in original['cases']:
        mode = case['mode']
        if mode == 'restart' or (args.script_only and mode != 'script_random'):
            continue
        kind = {'script_random': 'rng_script', 'raw': 'rng_raw', 'direction': 'rng_direction',
                'wander': 'rng_wander', 'follow': 'rng_follow'}[mode]
        request = {'kind': kind, 'seed': case['initial_seed']}
        for field in ('old_count', 'step', 'x', 'y', 'stationary'):
            if field in case:
                request[field] = int(case[field])
        cases.append(case)
        requests.append(request)
        if mode == 'raw':
            cases.append({'mode': 'startup', 'initial_seed': case['initial_seed'], **case['startup']})
            requests.append({'kind': 'rng_startup', 'seed': case['initial_seed']})
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for start in range(0, len(requests), 64):
            actual.extend(client.command('agi_fixtures', cases=requests[start:start + 64])['results'])
        client.close()
    except BaseException:
        client.abort()
        raise
    assert len(actual) == len(cases) == len(requests), "Incomplete fixture response"
    comparisons = []
    for case, result in zip(cases, actual):
        if 'stream' in case:
            assert len(result['values']) == 512
            for i, (expected, value) in enumerate(zip(case['stream'], result['values'])):
                want = {'value': expected['value']}
                got = {'value': value}
                if not args.script_only:
                    want.update(seed=expected['seed'], draws=expected['draws'])
                    got.update(seed=result['seeds'][i], draws=result['draw_counts'][i])
                comparisons.append({'seed': case['initial_seed'], 'mode': case['mode'], 'index': i,
                                    'original': want, 'ce': got, 'equal': want == got})
        else:
            fields = ('direction', 'count', 'seed', 'draws')
            if case['mode'] == 'follow':
                fields += ('motion', 'completion')
            if case['mode'] == 'startup':
                want = {'seed': case['seed_after_startup'], 'draws': case['draws']}
            else:
                want = {key: case[key] for key in fields}
            got = {key: result[key] for key in want}
            comparisons.append({'input': {k: v for k, v in case.items() if k != 'stream'},
                                'mode': case['mode'], 'original': want, 'ce': got, 'equal': want == got})
    failures = [c for c in comparisons if not c['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'outputs': len(comparisons),
              'mismatches': len(failures), 'first_divergence': failures[0] if failures else None,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'comparisons': comparisons,
              'limitations': ['Controlled internal seeds; does not compare host entropy source',
                              'Controlled raw/script/direction and motion consumers; full scheduler interleaving and native lifecycle remain separate']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
