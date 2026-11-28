#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original-derived stopped-save lifecycle, compiled cold restore and movement.

Actual authored resources and save backends; only this client's owned manual
slot is written. Forest x/time/animation phase differ with asynchronous input.
"""
import argparse
import hashlib
import json
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, ego, key, state, wait_for


def original_fields(snapshot, exact_pose):
    result = dict(room=snapshot['room'], y=snapshot['ego']['y'], direction=snapshot['ego']['direction'],
                  views=snapshot['loaded_views'], logics=snapshot['active_logics'],
                  count=snapshot['registration']['active_count'], slots=snapshot['registration']['slots'])
    if exact_pose:
        result.update(x=snapshot['ego']['x'], history=snapshot['ego_history'])
    return result


def compiled_fields(snapshot, exact_pose):
    obj = ego(snapshot)
    slots = list(snapshot['st_registration_slots'])
    slots += [None] * (8-len(slots))
    result = dict(room=snapshot['room'], y=obj['y'], direction=obj['direction'],
                  views=snapshot['st_loaded_views'], logics=snapshot['v1_logics'],
                  count=snapshot['st_registration_count'], slots=slots)
    if exact_pose:
        result.update(x=obj['x'], history=dict(previous_x=obj['previous_x'], previous_y=obj['previous_y'],
                                            step=obj['step_size'], period=obj['cycle_time'], count=obj['cycle_count']))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'game', 'extra', 'artifacts', 'original'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    original = json.loads(args.original.read_text())
    assert original['original_interpreter_sha256'] == IDENTITY and original['result'] == 'PASS'
    assert original['source_disks_unchanged'] and original['save_disk_unchanged_by_restore']
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts / 'run'
    client = None
    comparisons = []

    def launch(transcript):
        nonlocal client
        client = Client(args.exe.resolve(), root.resolve(), args.extra.resolve(), transcript=args.artifacts/transcript)
        client.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(client)
        return wait_for(client, lambda s:s['can_save'])

    def forest():
        key(client, 275)
        wait_for(client, lambda s:s['room'] == 2 and not s['v1_variables'][13] and ego(s)['flags'] & 1, seconds=30)
        key(client, 275)
        client.command('advance', frames=2)
        result = state(client)
        assert ego(result)['direction'] == 0 and ego(result)['previous_x'] == ego(result)['x']
        assert ego(result)['previous_y'] == ego(result)['y']
        return result

    def compare(label, want, got, exact_pose):
        expected, actual = original_fields(want, exact_pose), compiled_fields(got, exact_pose)
        comparisons.append(dict(stage=label, original=expected, ce=actual, equal=expected == actual))
        assert expected == actual, comparisons[-1]

    try:
        before = launch('initial.jsonl')
        compare('before save', original['before_save'], before, True)
        client.command('save', slot=1, description='Original-derived room persistence')
        compare('diverged', original['diverged'], forest(), False)
        client.close()
        client = None
        save = root / 'saves/cli-game.001'
        saved_hash = hashlib.sha256(save.read_bytes()).hexdigest()
        launch('cold.jsonl')
        forest()  # Displace the fresh world before the cold-process restore.
        client.command('load', slot=1)
        restored = wait_for(client, lambda s:s['room'] == 1 and s['can_save'] and not s['v1_variables'][13])
        compare('cold restored', original['restored'], restored, True)
        assert hashlib.sha256(save.read_bytes()).hexdigest() == saved_hash
        compare('continued room movement', original['continued'], forest(), False)
        client.close()
        client = None
    except BaseException as error:
        if client:
            client.abort()
        report = dict(result='MISMATCH' if any(not c['equal'] for c in comparisons) else 'FAIL',
                      error=str(error), comparisons=comparisons,
                      exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      original_report_sha256=hashlib.sha256(args.original.read_bytes()).hexdigest())
        (args.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
        raise
    report = dict(result='PASS', comparisons=comparisons,
                  exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  original_report_sha256=hashlib.sha256(args.original.read_bytes()).hexdigest(),
                  save_unchanged_by_restore=True, save_sha256=saved_hash,
                  limitations=original['limitations'] + ['CE uses a fresh process and its native manual-slot backend',
                                                        'One stopped-ego beach save; not all moving-save/restart histories'])
    (args.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS: original full restore and compiled cold restore reproduce room/resources/previous position and subsequent movement')


if __name__ == '__main__':
    main()
