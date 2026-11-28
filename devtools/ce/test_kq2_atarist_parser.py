#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Real prompt regressions for original ST unknown-word rejection.

Use independent original CPU differential corpus for token-level equivalence.
This pilot exercises the actual prompt, script dispatch, console and editing.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client
from test_kq2_atarist import enter_game, say, state, wait_for, key, text
from audit_agi_atarist import IDENTITY
from agi_atarist_original_parser_lifecycle import console_response


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--original-lifecycle', type=Path)
    ap.add_argument('--original-editor', type=Path)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    results = []
    original = None
    if args.original_lifecycle:
        original = json.loads(args.original_lifecycle.read_text())
        assert original['result'] == 'PASS' and original['original_interpreter_sha256'] == IDENTITY
        assert not any((args.original_lifecycle.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
        commands = [p['command'] for p in original['parser_phases']]
        base = ['look tree','look tree xyzzy','look tree!','look tree']
        assert commands in (base, base+['','x'*45,'look tree'])
    editor = None
    if args.original_editor:
        editor = json.loads(args.original_editor.read_text())
        assert editor['result']=='PASS' and editor['original_interpreter_sha256']==IDENTITY
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        expected = c.command('resource_messages', logic=152)['messages'][23]
        commands = [('look tree', expected),
                              ('look tree xyzzy', 'I don\'t understand "xyzzy".'),
                              ('look tree!', 'I don\'t understand "tree!".'),
                              ('look tree', expected)]
        if original and len(original['parser_phases']) >= 7:
            console = original['parser_phases'][5]['console']
            overflow_response = console_response(console)
            commands += [('', ''), ('x'*45, overflow_response), ('look tree', expected)]
        if editor:
            limit = next(r for r in editor['results'] if r['input_length']==85)
            assert limit['accepted_length']==79
            commands += [('x'*85,limit['response']),('look tree',expected)]
        for index, (command, want) in enumerate(commands):
            before = state(c)['print_serial']
            if len(command)>38:
                text(c,command)
                c.command('screenshot') # Observe retained long prompt before submission.
                key(c,13,13)
            else:
                say(c, command)
            if command:
                current = wait_for(c, lambda s: s['print_serial'] > before)
                assert current['last_print'] == want, (command, current['last_print'], want)
            else:
                time.sleep(.2);current = state(c)
                assert current['print_serial'] == before, current
            if current['inner_loop'] != -1:
                key(c, 32, 32)
            wait_for(c, lambda s: s['inner_loop'] == -1)
            time.sleep(.2)
            settled = state(c)
            assert settled['last_print'] == want if command else settled['print_serial'] == before
            if original and index < len(original['parser_phases']):
                phase = original['parser_phases'][index]
                response = console_response(phase['console'])
                assert ' '.join(want.split()) == response, (want,response)
                assert settled['v1_variables'][9] == phase['settled']['variables'][9] == 0
                assert settled['v1_variables'][11] == phase['settled']['variables'][11] == 0
            assert settled['v1_variables'][9] == settled['v1_variables'][11] == 0
            c.command('screenshot')
            results.append({'command': command, 'response': want, 'acknowledged_native': current['inner_loop'] != -1, 'settled_parser_state': [settled['v1_variables'][i] for i in (9,11)]})
        c.close()
    except BaseException as error:
        c.abort()
        (args.artifacts/'summary.json').write_text(json.dumps(dict(result='FAIL',error=str(error),results=results,
            failure_response=current.get('last_print') if 'current' in locals() else None,
            exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
            original_lifecycle_sha256=hashlib.sha256(args.original_lifecycle.read_bytes()).hexdigest() if original else None),indent=2)+'\n')
        raise
    (args.artifacts / 'summary.json').write_text(json.dumps({
        'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        'results': results,
        'original_lifecycle_sha256': hashlib.sha256(args.original_lifecycle.read_bytes()).hexdigest() if original else None,
        'original_editor_sha256': hashlib.sha256(args.original_editor.read_bytes()).hexdigest() if editor else None,
        'limitations': ['Normal prompt acceptance/rejection/recovery and settled v9/v11; input cadence and alternate command-window editing remain WP6',
                        'Original console removes incremental underscore-cursor echoes and normalizes response whitespace; not pixel equality']}, indent=2) + '\n')
    print('PASS: real prompt accepts look tree and rejects unknown suffix/punctuation without executing the action')


if __name__ == '__main__':
    main()
