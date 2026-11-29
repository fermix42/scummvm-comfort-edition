#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native SCI profile/dispatch check. Input acknowledgements are not gameplay passes."""
import argparse
import json
import time
from pathlib import Path

from test_cli_client import Client


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--extra', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--root', type=Path, required=True)
    p.add_argument('--game', required=True)
    p.add_argument('--platform', default='macintosh')
    p.add_argument('--version', type=int, required=True)
    p.add_argument('--sci0-table', action='store_true')
    a = p.parse_args()
    client = Client(a.exe, a.root, a.extra)
    try:
        client.launch(a.data, a.platform, game=a.game, engine='sci')
        time.sleep(2)
        reply = client.command('inspect', timeout=15)
        state = reply['adapter']
        assert state['ok'], state
        assert state['sci_version'] == a.version, state
        if a.sci0_table:
            # Compare every selected slot with the independently read public
            # SCI0 table, including the four inserted file operations.
            import re
            repo = Path(__file__).resolve().parents[2]
            source = (repo / 'engines/sci/engine/kernel_tables.h').read_text()
            table = source.split('s_defaultKernelNames[] = {', 1)[1].split('};', 1)[0]
            expected = re.findall(r'/\*0x[0-9a-f]+\*/\s*"([^"]+)"', table)
            expected[0x29:0x29] = ['FOpen', 'FPuts', 'FGets', 'FClose']
            expected[0x55] = 'DoAvoider'
            expected = expected[:0x72]
            constants = (repo / 'engines/sci/engine/kernel.h').read_text()
            sleep_id = int(re.search(r'kScummVMSleepId\s*=\s*(0x[0-9a-f]+|\d+)', constants)[1], 0)
            expected += ['Dummy'] * (sleep_id - len(expected)) + ['ScummVMSleep']
            assert state['kernel_names'] == expected, (state['kernel_names'], expected)
        client.command('screenshot', timeout=15)
        client.close()
        print(json.dumps({'profile_pass': True, 'kernel_slots': len(state['kernel_names']),
                          'state': state, 'gameplay_qualified': False}))
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
