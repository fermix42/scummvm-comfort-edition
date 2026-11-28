#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check ordinary DOS KQ2 movement and native save compatibility after ST changes."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client
from test_kq2_atarist import key, state, ego


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        c.launch(args.game.resolve(), 'dos', 'kq2', 'agi')
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            s = state(c)
            if s.get('room') == 1 and s.get('player_control') and s.get('objects'):
                break
            key(c, 13, 13)
            time.sleep(.2)
        else:
            raise AssertionError(s)
        before = ego(s)
        c.command('input', kind='key', key=275, ascii=0, phase='down')
        c.command('advance', frames=8)
        c.command('input', kind='key', key=275, ascii=0, phase='up')
        after = state(c)
        assert ego(after)['x'] > before['x'] and 'v1_variables' not in after
        assert after['can_save'] and after['can_load']
        c.command('save', slot=2, description='DOS save API')
        c.command('load', slot=2)
        assert state(c)['room'] == 1
        assert gzip.decompress((args.artifacts / 'run/saves/cli-game.002').read_bytes())[35] == 11
        c.command('screenshot')
        c.close()
    except BaseException:
        c.abort()
        raise
    result = {'result': 'PASS', 'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'before': before, 'after': after, 'save_version': 11}
    (args.artifacts / 'summary.json').write_text(json.dumps(result, indent=2) + '\n')
    print('PASS DOS KQ2 AGI v2 gameplay, movement, native save/load and format 11')


if __name__ == '__main__':
    main()
