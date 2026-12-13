#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check bounded MacVenture inspection on an installed game in an isolated root.

This checks the native observation contract, not original-interpreter fidelity
or gameplay completion. No game resources or reference fixtures are included.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--game', required=True,
                        choices=('shadowgate', 'deja_vu', 'deja_vu2', 'uninvited'))
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, args.root, extra)
    try:
        client.launch(args.data.resolve(), 'macintosh', game=args.game, engine='macventure')
        deadline = time.monotonic() + 30
        previous = None
        stable = 0
        while time.monotonic() < deadline:
            state = client.command('inspect')['adapter']
            if not state.get('available'):
                assert state.get('error') == 'not_initialized', state
                time.sleep(0.1)
                continue
            assert type(state['random_seed']) is int and 0 <= state['random_seed'] <= 0xFFFFFFFF
            assert all(type(state[name]) is bool for name in
                       ('pending_interaction', 'sound_playing', 'waiting_for_sound'))
            globals_ = state['globals_signed16']
            objects = state['object_attributes_signed16']
            assert 0 < len(objects) <= 2048, len(objects)
            assert len(globals_) <= 1024, len(globals_)
            assert all(len(attributes) <= 64 for attributes in objects)
            assert all(type(value) is int and -32768 <= value <= 32767
                       for value in globals_)
            assert all(type(value) is int and -32768 <= value <= 32767
                       for attributes in objects for value in attributes)
            assert isinstance(state['scripts']['frames'], list)
            interface = state['interface']
            assert len(interface['windows']) <= 64
            assert len(interface['controls']) <= 32
            assert len(interface['menus']) <= 16
            assert len(interface['window_order']) <= 64
            assert type(interface['console_scroll']) is int and interface['console_scroll'] >= 0
            assert 9 <= interface['console_font_size'] <= 32
            for window in interface['windows']:
                for name in ('bounds', 'inner_bounds'):
                    left, top, right, bottom = window[name]
                    assert left <= right and top <= bottom, window
            # Initialization can expose the world while the title is still running.
            if not state['scripts']['recent_calls']:
                time.sleep(0.1)
                continue
            current = (state['room'], state['random_seed'], globals_, objects, state['console_tail'],
                       state['halted'], state['click_to_continue'], interface)
            stable = stable + 1 if current == previous else 0
            if stable >= 3:
                break
            previous = current
            time.sleep(0.2)
        else:
            raise AssertionError('No stable native observation within 30 seconds')
        coverage = client.command('macventure_coverage')
        coverage.pop('id', None)
        assert coverage['instructions'] > 0
        assert len(coverage['opcode_counts']) == 256
        assert len(coverage['scripts']) <= 4096
        assert coverage['bitmap_bytes'] <= 1024 * 1024
        assert not coverage['truncated']
        assert not coverage['dispatch_truncated'] and not coverage['branches_truncated']
        assert coverage['branch_record_bytes'] <= 1024 * 1024
        assert 0 < len(coverage['branches']) <= 16384
        assert sum(len(bytes.fromhex(row['offset_bitmap_lsb0']))
                   for row in coverage['scripts']) == coverage['bitmap_bytes']
        bitmaps = {row['script']: bytes.fromhex(row['offset_bitmap_lsb0'])
                   for row in coverage['scripts']}
        keys = []
        decisions = [0] * 256
        for branch in coverage['branches']:
            script, offset, opcode = (branch[name] for name in ('script', 'offset', 'opcode'))
            assert 0 <= script < 65536 and 0 <= offset < 65536
            assert 0xb0 <= opcode <= 0xb5
            assert branch['fallthrough'] == offset + (2 if opcode & 1 else 3)
            delta = branch['target'] - branch['fallthrough']
            assert (-128 <= delta <= 127) if opcode & 1 else (-32768 <= delta <= 32767)
            assert branch['taken_count'] >= 0 and branch['fallthrough_count'] >= 0
            if opcode < 0xb2:
                assert branch['fallthrough_count'] == 0
            count = branch['taken_count'] + branch['fallthrough_count']
            assert count > 0
            decisions[opcode] += count
            assert bitmaps[script][offset // 8] & (1 << (offset & 7))
            keys.append((script, offset))
        assert keys == sorted(set(keys))
        assert all(coverage['opcode_counts'][opcode] == 0xffffffff
                   or decisions[opcode] <= coverage['opcode_counts'][opcode]
                   for opcode in range(0xb0, 0xb6))
        repeated = client.command('macventure_coverage')
        repeated.pop('id', None)
        assert repeated == coverage
        result = {'game': args.game, 'result': 'PASS',
                  'exe_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                  'objects': len(objects), 'globals': len(globals_),
                  'covered_scripts': len(coverage['scripts']),
                  'instructions_observed': coverage['instructions'],
                  'branch_sites_observed': len(coverage['branches']),
                  'branch_decisions_observed': sum(decisions),
                  'scope': 'bounded native inspection, branch-decision observations and stable repeated reads only'}
        client.close()
        client.root.with_suffix('.inspection.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
