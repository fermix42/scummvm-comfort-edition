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
from test_kq2_atarist import enter_game, key, say, state, ego, wait_for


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
        def walk_to(scan, axis, target, increasing):
            key(client, scan)
            wait_for(client, lambda s: (ego(s)[axis] >= target if increasing else ego(s)[axis] <= target), seconds=30)
            key(client, scan)
            client.command('advance', frames=2)
        if original.get('north_boundary_checked'):
            say(client, 'slow')
            walk_to(275, 'x', 128, True)
            assert ego(state(client))['x'] == 128
            say(client, 'normal')
            walk_to(273, 'y', 37, False)
            key(client, 273)
            client.command('advance', frames=20)
            boundary = state(client)
            want = original['north_boundary']
            expected = dict(room=want['room'], x=want['ego']['x'], y=want['ego']['y'], direction=want['ego']['direction'])
            actual = dict(room=boundary['room'], **{k:ego(boundary)[k] for k in ('x', 'y', 'direction')})
            comparisons.append(dict(contract='authored northern beach limit', original=expected, ce=actual, equal=expected == actual))
            key(client, 273)
            client.command('advance', frames=2)
            say(client, 'slow')
            walk_to(274, 'y', 100, True)
            say(client, 'normal')
        for transition in original['room_transitions']:
            scan = {72:273, 80:274, 77:275, 75:276}[transition.get('scan', 77 if transition['settled']['room'] == 2 else 75)]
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
            if 'loaded_views' in want:
                expected['loaded_views'] = want['loaded_views']
                actual['loaded_views'] = got['st_loaded_views']
                expected['active_logics'] = want['active_logics']
                actual['active_logics'] = got['v1_logics']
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
                  limitations=['Selected actual authored transitions, without resource or script substitutions',
                               'Asynchronous input timing: x/time/cel phase not compared',
                               'No complete-room/resource/subsystem qualification claim'])
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(report['result'], comparisons)
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
