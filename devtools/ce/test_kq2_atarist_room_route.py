#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare authored beach/forest transition contracts with original gameplay.

Input timing differs between IKBD/VBL and the host request transport. Compare
settled lifecycle fields, not asynchronous elapsed time or first-frame positions.
"""
import argparse
import hashlib
import json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, key, state, ego, wait_for


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'game', 'extra', 'artifacts', 'original'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    original = json.loads(args.original.read_text())
    assert original['original_interpreter_sha256'] == IDENTITY
    assert original['result'].startswith('PASS') and original['source_disks_unchanged']
    assert len(original['room_transitions']) == 2
    args.artifacts.mkdir(parents=True, exist_ok=False)
    client = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    comparisons = []
    try:
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        for scan, transition in zip((275, 276), original['room_transitions']):
            want = transition['settled']
            before = state(client)
            key(client, scan)
            wait_for(client, lambda s: s['room'] == want['room'] and s['inner_loop'] == -1 and
                     ego(s)['flags'] & 1 and not s['v1_variables'][13], seconds=25)
            key(client, scan)
            client.command('advance', frames=2)
            got = state(client)
            original_slots = want['registration']['slots']
            slots = list(got['st_registration_slots'])
            slots += [None] * (8 - len(slots))
            expected = dict(room=want['room'], previous=want['variables'][2],
                            y=want['ego']['y'], direction=want['ego']['direction'],
                            active=want['registration']['active_count'], slots=original_slots)
            actual = dict(room=got['room'], previous=got['v1_variables'][2],
                          y=ego(got)['y'], direction=ego(got)['direction'],
                          active=got['st_registration_count'], slots=slots)
            comparisons.append(dict(original=expected, ce=actual, equal=expected == actual,
                                    ce_departure_room=before['room'], ce_x=ego(got)['x'],
                                    original_x=want['ego']['x']))
        client.close()
    except BaseException:
        client.abort()
        raise
    failed = any(not c['equal'] for c in comparisons)
    report = dict(result='MISMATCH' if failed else 'PASS', comparisons=comparisons,
                  exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  original_report_sha256=hashlib.sha256(args.original.read_bytes()).hexdigest(),
                  limitations=['Two actual authored transitions, without resource or script substitutions',
                               'Asynchronous input timing: x/time/cel phase not compared',
                               'No complete-room/resource/subsystem qualification claim'])
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(report['result'], comparisons)
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
