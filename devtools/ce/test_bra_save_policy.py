#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise BRA manual save boundaries, ownership and cold restores.

Uses normal menu/world input and production save/load APIs in an isolated root.
Requires installed DOS or Amiga game data; no fixtures or assets are included.
"""
import argparse
import hashlib
import gzip
import json
from pathlib import Path
import time
import zlib
from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--platform', choices=('dos', 'amiga'), required=True)
    args = parser.parse_args()
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    root = args.root.resolve()
    exe = args.exe.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    client = Client(exe, root, extra, offscreen=True)
    (root / 'profile.ini').write_text(
        '[scummvm]\nconfirm_exit=false\nconsole=false\n'
        'enable_unsupported_game_warning=false\nautosave_period=90\n'
        f'[cli-game]\nengineid=parallaction\ngameid=bra\nplatform={args.platform}\n'
        f'path={args.data.resolve()}\ncheck_gamedata=false\n')
    result = dict(platform=args.platform,
                  exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), rejected=[])

    def state():
        return client.command('inspect')['adapter']

    def files(pattern='*'):
        return {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                for p in (root / 'saves').glob(pattern) if p.is_file()}

    def reject(operation, slot):
        before = files()
        response = client.command('input', kind='logical', action='save_policy_probe',
                                  operation=operation, slot=slot, check=False)
        assert not response['ok'], (operation, slot, response)
        assert files() == before, ('rejected request changed files', operation, slot)
        result['rejected'].append([operation, slot])

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.08)

    def inventory_pick(x, y):
        client.command('input', kind='mouse_move', x=155, y=218)
        client.command('input', kind='mouse_button', x=155, y=218, button=2, phase='down')
        time.sleep(.2)
        client.command('input', kind='mouse_move', x=x, y=y)
        time.sleep(.2)
        client.command('input', kind='mouse_button', x=x, y=y, button=2, phase='up')
        time.sleep(.2)

    def identity(value):
        return {key: value[key] for key in
                ('part', 'location', 'character', 'x', 'y', 'global_flags', 'inventory')}

    try:
        client.launch(args.data.resolve(), args.platform, 'bra', 'parallaction')
        time.sleep(35)
        assert state()['autosave_slot'] == 0 and not state()['can_save']
        assert not client.command('saves')['saves']
        for slot in (-1, 0, 1, 99, 100, 999):
            reject('automatic', slot)
        reject('manual', 0)
        for slot in (-1, 100, 999):
            reject('manual', slot)
            reject('load', slot)
        reject('load', 0)
        click(300, 230 if args.platform == 'dos' else 270)
        time.sleep(4)
        for _ in range(34):
            current = state()
            if current['location'].lower() == 'camalb' and current['can_save']:
                break
            click(300, 200)
            time.sleep(.6)
        else:
            raise AssertionError(('bedroom not reached', current))
        initial_items = current['inventory']
        inventory_pick(78, 139)  # Hand verb in the actual inventory.
        click(155, 218)  # Pick up the remote.
        time.sleep(4)
        assert len(state()['inventory']) == len(initial_items) + 1
        inventory_pick(600, 380)  # Release outside inventory to restore the arrow.
        session_a = client.command('session_create', title='BRA policy A')['session']
        for slot in (1, 99):
            client.command('save', slot=slot, description=f'BRA manual {slot}')
        saved = identity(state())
        rows = client.command('saves')['saves']
        assert {row['chooser_slot'] for row in rows} == {1, 99}
        for row in rows:
            assert row['manual_allowed'] and not row['write_protected']
            assert row['deletable'] and not row['autosave'] and row['session'] == session_a
        for slot in (-1, 1, 99, 100, 999):
            reject('automatic', slot)
        reject('manual', 0)
        for slot in (-1, 100, 999):
            reject('manual', slot)
            reject('load', slot)
        client.command('input', kind='logical', action='save_policy_probe', operation='automatic', slot=0)
        auto = next(r for r in client.command('saves')['saves'] if r['chooser_slot'] == 0)
        assert auto['autosave'] and auto['write_protected'] and auto['deletable'] and not auto['manual_allowed']
        reject('manual', 0)
        result['autosave'] = auto
        old_auto = hashlib.sha256((root / 'saves/bra.000').read_bytes()).hexdigest()
        deadline = time.monotonic() + 100
        while time.monotonic() < deadline and hashlib.sha256((root / 'saves/bra.000').read_bytes()).hexdigest() == old_auto:
            client.command('status')
            time.sleep(.1)
        assert hashlib.sha256((root / 'saves/bra.000').read_bytes()).hexdigest() != old_auto, 'periodic autosave missing'
        result['periodic_autosave'] = True
        payloads = files('bra.???')
        client.command('screenshot')
        click(450, 360)
        time.sleep(3)
        assert identity(state()) != saved
        client.command('session_create', title='BRA policy B')
        client.command('load', slot=0)
        time.sleep(1)
        assert identity(state()) == saved
        assert client.command('status')['session'] == session_a
        assert files('bra.???') == payloads
        # Invalid-load checks run in the menu, where automatic saves are deferred.
        # Gameplay loads of other slots legitimately trigger a pre-load autosave.
        for phase in ('down', 'up'):
            client.command('input', kind='action', map='parallaction', action='MENU', phase=phase)
        time.sleep(.4)
        invalid = root / 'saves/bra.098'
        invalid.write_bytes(b'Invalid BRA snapshot')
        before = files('bra.???')
        assert not client.command('load', slot=98, check=False)['ok']
        assert files('bra.???') == before and identity(state()) == saved
        raw = (root / 'saves/bra.099').read_bytes()
        decoded = bytearray(gzip.decompress(raw) if raw[:2] == b'\x1f\x8b' else raw)
        damaged = decoded.copy()
        damaged[14] ^= 0xff
        invalid.write_bytes(gzip.compress(damaged))
        before = files('bra.???')
        assert not client.command('load', slot=98, check=False)['ok'], 'checksum damage accepted'
        assert files('bra.???') == before and identity(state()) == saved
        size = int.from_bytes(damaged[6:10], 'little')
        damaged[10:14] = zlib.crc32(damaged[14:14 + size]).to_bytes(4, 'little')
        invalid.write_bytes(gzip.compress(damaged))
        before = files('bra.???')
        assert not client.command('load', slot=98, check=False)['ok'], 'foreign platform accepted'
        assert files('bra.???') == before and identity(state()) == saved
        invalid.write_bytes(gzip.compress(decoded[:20]))
        before = files('bra.???')
        assert not client.command('load', slot=98, check=False)['ok'], 'truncated payload accepted'
        assert files('bra.???') == before and identity(state()) == saved
        invalid.unlink()
        client.command('screenshot')
        client.close()
        client = Client(exe, root, extra, offscreen=True,
                        transcript=root.parent / (root.name + '-cold.jsonl'))
        client.launch(args.data.resolve(), args.platform, 'bra', 'parallaction')
        time.sleep(35)
        client.command('load', slot=0)
        time.sleep(1)
        assert identity(state()) == saved
        assert files('bra.???') == payloads
        assert client.command('status')['session'] == session_a
        client.command('screenshot')
        client.close()
        result.update(result='PASS', saved=saved, rows=rows, payload_hashes=payloads)
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print('PASS:', args.platform, 'manual slots, rejection, ownership and cold restore')
    except BaseException:
        client.abort()
        raise


if __name__ == '__main__':
    main()
