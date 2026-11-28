#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the unskipped ST intro and check actual YM writes against Sierra's driver."""
import argparse
import json
from pathlib import Path
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--original-report', type=Path)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    client = Client(args.exe, args.artifacts / 'run', args.extra)
    samples = []
    try:
        client.launch(args.game, 'atari', 'kq2', 'agi')
        deadline = time.monotonic() + 180
        last_room = None
        while time.monotonic() < deadline:
            current = client.command('inspect')['adapter']
            samples.append(current)
            if current['room'] != last_room:
                print('Room', current['room'], 'cycle', current['cycles_completed'], flush=True)
                last_room = current['room']
            if current['room'] == 1 and current['cycles_completed'] > 10 and current['can_save'] and not current['v1_variables'][13] and not current['v1_variables'][15]:
                break
            time.sleep(.2)
        else:
            raise AssertionError(samples[-1])
        assert {97, 104, 1}.issubset({s['room'] for s in samples})
        assert all(not s['sound']['playing'] for s in samples if s['room'] == 97)
        # The original script returns to (33,82), then repositions by v24=-3,
        # v25=0 for the reverse sit-down and hat animations. Operand numbers
        # 24/25 must never become coordinate offsets.
        hat = [o for s in samples if s['room'] == 104
               for o in s['objects'] if o['id'] == 0 and o['view'] in (163, 166)]
        assert {o['view'] for o in hat} == {163, 166}, hat
        assert all((o['x'], o['y']) == (30, 82) for o in hat), hat
        assert any(s['sound']['playing'] for s in samples)
        # Sound 0: 649 data ticks, completion on 650, silence on 651.
        # FNV-1a covers every actual (register,value) write, including silence.
        assert any(s['sound']['generator'].get('ticks') == 651
                   and s['sound']['generator'].get('writes') == 652
                   and s['sound']['generator'].get('register_hash') == 2689502765
                   for s in samples), samples[-1]['sound']
        assert samples[-1]['sound']['generator']['name'] == 'atari-st-ym2149'
        if args.original_report:
            from audit_agi_atarist import IDENTITY
            original=json.loads(args.original_report.read_text(encoding='utf-8'))
            assert original['result']=='PASS' and original['original_interpreter_sha256']==IDENTITY
            assert not any((args.original_report.parent/n).exists() for n in ('INVALID.txt','INCOMPLETE.txt'))
            target=original['beach_before_move']['ego']
            e=next(o for o in samples[-1]['objects'] if o['id']==0)
            assert (e['x'],e['y'])==(target['x'],target['y']),(e,target)
            assert all(o['identity']==o['id'] for o in samples[-1]['objects'])

        client.command('screenshot')
        client.close()
    except BaseException:
        client.abort()
        raise
    (args.artifacts / 'summary.json').write_text(json.dumps(
        {'result': 'PASS', 'samples': samples}, indent=2) + '\n')
    print('PASS: unskipped intro and original-driver YM register trace', flush=True)


if __name__ == '__main__':
    main()
