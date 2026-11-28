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
from test_kq2_atarist import enter_game, say, state, wait_for, key


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    results = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        expected = c.command('resource_messages', logic=152)['messages'][23]
        for command, want in [('look tree', expected),
                              ('look tree xyzzy', 'I don\'t understand "xyzzy".'),
                              ('look tree!', 'I don\'t understand "tree!".')]:
            before = state(c)['print_serial']
            say(c, command)
            current = wait_for(c, lambda s: s['print_serial'] > before)
            assert current['last_print'] == want, (command, current['last_print'], want)
            if current['inner_loop'] != -1:
                key(c, 32, 32)
            wait_for(c, lambda s: s['inner_loop'] == -1)
            time.sleep(.2)
            assert state(c)['last_print'] == want
            c.command('screenshot')
            results.append({'command': command, 'response': want})
        c.close()
    except BaseException:
        c.abort()
        raise
    (args.artifacts / 'summary.json').write_text(json.dumps({
        'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
        'results': results}, indent=2) + '\n')
    print('PASS: real prompt accepts look tree and rejects unknown suffix/punctuation without executing the action')


if __name__ == '__main__':
    main()
