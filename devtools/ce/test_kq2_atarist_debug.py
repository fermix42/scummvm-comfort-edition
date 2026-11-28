#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reach original logic 99 through its authored commands and test numeric ops.

Uses the game's own debug enable phrase, room transition and commands; no patched
scripts, arbitrary VM program, direct state setter or owner save is used.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client
from test_kq2_atarist import enter_game, key, say, state, text, wait_for


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        ap.add_argument('--' + name, required=True, type=Path)
    ap.add_argument('--expect-missing', action='store_true')
    ap.add_argument('--original-numeric', type=Path)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    result = {'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()}
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        say(c, 'fast talk')
        c.command('advance', frames=2)
        key(c, 275)
        wait_for(c, lambda s: s['room'] == 2 and s['inner_loop'] == -1, seconds=20)
        key(c, 275)
        c.command('advance', frames=2)
        assert 99 in state(c)['v1_logics'], state(c)
        result['logic99_runtime_reached'] = True
        before = state(c)
        say(c, 'show flag')
        if args.expect_missing:
            time.sleep(1)
            assert state(c)['inner_loop'] == -1
            log = (args.artifacts / 'run-stderr.log').read_text(errors='replace')
            assert 'Unknown opcode: 44' in log and 'Unknown opcode: 47' in log, log[-1000:]
            result['result'] = 'EXPECTED MISSING HANDLERS'
        else:
            wait_for(c, lambda s: s['inner_loop'] == 1)
            text(c, '6')
            key(c, 13, 13)
            want = f"Flag 6: {before['v1_variables'][6]}"
            wait_for(c, lambda s: s['last_print'] == want and s['inner_loop'] == -1)
            result['printvar'] = want
            say(c, 'set flag')
            wait_for(c, lambda s: s['inner_loop'] == 1)
            serial = state(c)['print_serial']
            text(c, '6')
            key(c, 13, 13)
            wait_for(c, lambda s: s['inner_loop'] == 1 and s['print_serial'] > serial)
            text(c, '42')
            key(c, 13, 13)
            wait_for(c, lambda s: s['inner_loop'] == -1 and s['v1_variables'][6] == 42)
            result['indirect_assignment'] = 42
            say(c, 'get object')
            wait_for(c, lambda s: s['inner_loop'] == 1)
            text(c, '3')
            key(c, 13, 13)
            after = wait_for(c, lambda s: s['inner_loop'] == -1 and s['object_locations'][3] == 249)
            result['get_variable_object'] = after['object_locations'][3]
            if args.original_numeric:
                original = json.loads(args.original_numeric.read_text())
                assert original['original_interpreter_sha256'] == '7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e'
                comparisons = []
                for case in original['cases']:
                    say(c, 'set flag')
                    wait_for(c, lambda s: s['inner_loop'] == 1)
                    serial = state(c)['print_serial']
                    text(c, '27')
                    key(c, 13, 13)
                    wait_for(c, lambda s: s['inner_loop'] == 1 and s['print_serial'] > serial)
                    for value in case['keys']:
                        key(c, value, value)
                    actual = wait_for(c, lambda s: s['inner_loop'] == -1)['v1_variables'][27]
                    comparisons.append({'keys': case['keys'], 'original': case['value'], 'ce': actual})
                    assert actual == case['value'], comparisons[-1]
                result['numeric_comparisons'] = comparisons
            result['result'] = 'PASS'
        c.command('screenshot')
        c.close()
    except BaseException as error:
        result.update(result='FAIL', error=str(error))
        if 'comparisons' in locals():
            result['numeric_comparisons'] = comparisons
        (args.artifacts / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
        c.abort()
        raise
    (args.artifacts / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
