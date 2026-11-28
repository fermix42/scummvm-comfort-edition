#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original-derived stopped or moving save lifecycle, compiled cold restore and movement.

Actual authored resources and save backends; only this client's owned manual
slot is written. Forest x/time/animation phase differ with asynchronous input.
"""
import argparse
import gzip
import hashlib
import json
import struct
from pathlib import Path
from audit_agi_atarist import IDENTITY
from test_cli_client import Client
from test_kq2_atarist import enter_game, ego, key, state, wait_for
from test_kq2_atarist_restore_motion import object_offset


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
    parser.add_argument('--context-original', type=Path)
    args = parser.parse_args()
    original = json.loads(args.original.read_text())
    assert original['original_interpreter_sha256'] == IDENTITY and original['result'] == 'PASS'
    assert original['source_disks_unchanged'] and original['save_disk_unchanged_by_restore']
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts / 'run'
    client = None
    comparisons = []
    moving = original.get('moving_save', False)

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
        if moving:
            key(client, 275)
            client.command('advance', frames=1)
            before = state(client)
        compare('before save', original['before_save'], before, not moving)
        client.command('save', slot=1, description='Original-derived room persistence')
        saved_raw = gzip.decompress((root/'saves/cli-game.001').read_bytes())
        saved_object = object_offset(saved_raw)
        saved_x, saved_y = struct.unpack_from('>hh', saved_raw, saved_object+3)
        if moving:
            assert saved_raw[saved_object+23] == 3
            key(client, 275)
            client.command('advance', frames=2)
        compare('diverged', original['diverged'], forest(), False)
        client.close()
        client = None
        save = root / 'saves/cli-game.001'
        load_slot = 1
        if args.context_original:
            context = json.loads(args.context_original.read_text())
            assert context['result'] == 'PASS' and context['original_interpreter_sha256'] == IDENTITY
            assert all(r['after_active'] == 0 for r in context['results'])
            raw = bytearray(gzip.decompress(save.read_bytes()))
            assert raw[35] == 15 and raw[-280:-276] == b'STO1' and raw[-15:-11] == b'STM2'
            count = len(original['restored']['active_logics'])
            offset = len(raw)-280-count-3
            assert raw[offset:offset+2] == b'\xff\xff' and count > 1
            assert int.from_bytes(raw[offset-4:offset-2], 'big') == count
            assert int.from_bytes(raw[offset-2:offset], 'big', signed=True) == context['saved_global_logic']
            raw[offset:offset+2] = b'\x00\x01'
            save = root / 'saves/cli-game.002'
            save.write_bytes(gzip.compress(raw, mtime=0))
            load_slot = 2
        saved_hash = hashlib.sha256(save.read_bytes()).hexdigest()
        launch('cold.jsonl')
        forest()  # Displace the fresh world before the cold-process restore.
        client.command('load', slot=load_slot)
        restored = wait_for(client, lambda s:s['room'] == 1 and s['can_save'] and not s['v1_variables'][13])
        if moving:
            client.command('advance', frames=3)
            restored = state(client)
        compare('cold restored', original['restored'], restored, not moving)
        if moving:
            obj = ego(restored)
            assert obj['x'] > saved_x and obj['y'] == saved_y
            assert obj['previous_x'] == obj['x']-1 and obj['previous_y'] == obj['y']
            assert restored['st_input_direction'] == restored['st_key_direction'] == 3
        if args.context_original:
            client.command('advance', frames=2)
            observed = state(client)['logic']
            expected_global = context['saved_global_logic']
            comparisons.append(dict(stage='restore clears exclusive selection', original=expected_global,
                                    ce=observed, equal=observed == expected_global))
            assert observed == expected_global, comparisons[-1]
        assert hashlib.sha256(save.read_bytes()).hexdigest() == saved_hash
        if moving:
            key(client, 275)
            client.command('advance', frames=2)
            stopped = state(client)
            compare('stopped after restored motion', original['restored_stopped'], stopped, False)
            assert ego(stopped)['previous_x'] == ego(stopped)['x']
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
                  moving_save=moving, saved_pose=dict(x=saved_x,y=saved_y),
                  limitations=original['limitations'] + ['CE uses a fresh process and its native manual-slot backend',
                                                        'Selected beach save and forest continuation; timing/animation phase and other room histories excluded'])
    if args.context_original:
        report['context_original_sha256'] = hashlib.sha256(args.context_original.read_bytes()).hexdigest()
        report['limitations'] += ['Only the owned manual-slot2 serialized exclusive selector is set to valid index1',
                                  'Original final reset phase and actual saved global ID provide the context expectation']
    (args.artifacts/'summary.json').write_text(json.dumps(report, indent=2)+'\n')
    print('PASS: original full restore and compiled cold restore reproduce room/resources/previous position and subsequent movement')


if __name__ == '__main__':
    main()
