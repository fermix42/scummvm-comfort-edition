# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise DejaVu consecutive console pages through complete input gestures."""
import argparse
import hashlib
import json
import time
from pathlib import Path

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--quick-click', action='store_true',
                        help='Send press and release consecutively without an intervening observation')
    parser.add_argument('--keyboard', action='store_true', help='Use Return instead of the mouse')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    client = Client(args.exe.resolve(), args.out, repo / 'dists/engine-data')
    observations = []

    def input_edge(phase):
        if args.keyboard:
            client.command('input', kind='key', key=13, ascii=13, phase=phase)
        else:
            client.command('input', kind='mouse_button', x=220, y=20,
                           button=1, phase=phase)

    def observe(label):
        time.sleep(1)
        state = client.command('inspect')['adapter']
        client.command('screenshot', label=label)
        observations.append({'label': label, 'state': state})
        return state

    try:
        client.launch(args.data.resolve(), 'amiga', 'deja_vu', engine='macventure')
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            initial = client.command('inspect')['adapter']
            if initial.get('interface', {}).get('console_write_suspended'):
                break
            time.sleep(.1)
        else:
            raise AssertionError('Opening console page did not suspend')

        before = observe('initial')
        for index in range(4):
            assert before['click_to_continue'], 'Expected another opening page'
            input_edge('down')
            if args.quick_click:
                input_edge('up')
                released = observe(f'{index}-click')
                assert released['console_tail'] != before['console_tail'], 'Click failed to advance'
                assert released['click_to_continue'] == (index < 3), 'Click skipped a page'
                before = released
                continue
            down = observe(f'{index}-down')
            if args.keyboard:
                client.command('input', kind='key', key=13, ascii=13,
                               phase='down', repeat=True)
            held = observe(f'{index}-held')
            assert down['console_tail'] != before['console_tail'], 'Press failed to advance'
            assert down['click_to_continue'] == (index < 3), 'Unexpected opening page count'
            assert held['console_tail'] == down['console_tail'], 'Held button repeated'
            input_edge('up')
            released = observe(f'{index}-released')
            assert released['console_tail'] == held['console_tail'], 'Release skipped another page'
            assert released['click_to_continue'] == held['click_to_continue'], 'Release changed pending page'
            before = released
        assert not before['click_to_continue'], 'Opening text did not finish after four gestures'
        client.close()
        result = {'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  'quick_click': args.quick_click,
                  'keyboard': args.keyboard,
                  'observations': observations,
                  'scope': 'Amiga DejaVu usability policy: four complete gestures, four advances; hold and release never skip a page.'}
        (client.root / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    finally:
        if client.process.poll() is None:
            client.abort()


if __name__ == '__main__':
    main()
