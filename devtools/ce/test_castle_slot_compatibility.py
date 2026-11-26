#!/usr/bin/env python3
"""Preserve and cold-restore previous Castle slot-0/999 saves with the new layout.

--previous is a completed old test_castle_autosaves artifacts directory.
It is read-only evidence: the test operates on a new owned copy of its profile.
"""
import argparse
import configparser
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser()
    for name in ('exe', 'data', 'extra', 'artifacts', 'previous'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    run = root / 'run'
    client = None
    old = json.loads((args.previous / 'receipt.json').read_text())
    sessions = [s['session'] for s in old['autosaves']]
    old_files = {}
    for file in (args.previous / 'run/saves').iterdir():
        if file.is_file() and (file.suffix in ('.000', '.001', '.002', '.999') or '.ce-achievements.json' in file.name):
            old_files[file.name] = hashlib.sha256(file.read_bytes()).hexdigest()

    def digest(file):
        return hashlib.sha256((run / 'saves' / file).read_bytes()).hexdigest()

    def key(code, physical=False):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0,
                           phase=phase, map_physical=physical)
            time.sleep(.03)

    def action(name, keymap='freescape'):
        for phase in ('down', 'up'):
            client.command('input', kind='action', map=keymap, action=name, phase=phase)
            time.sleep(.05)

    def rows():
        listed = client.command('saves')['saves']
        for row in listed:
            assert row['display_slot'] == int(row['file'].rsplit('.', 1)[1]), row
            assert row['chooser_slot'] >= 1000, row
        return listed

    def position(file):
        data = (run / 'saves' / file).read_bytes()
        if data[:2] == b'\x1f\x8b':
            data = gzip.decompress(data)
        return struct.unpack_from('<Hfff', data)

    def save_new():
        before = {s['file'] for s in rows()}
        key(286, True)
        time.sleep(.15)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=100, y=100, button=1, phase=phase)
        time.sleep(.1)
        key(13)
        time.sleep(.2)
        assert not client.command('inspect')['scummvm_dialog']
        created = [s for s in rows() if s['file'] not in before]
        assert len(created) == 1, created
        slot = int(created[0]['file'][-3:])
        assert 1 <= slot <= 99 and '-autosave.' not in created[0]['file']
        return created[0]['file']

    def preserve():
        for file, expected in old_files.items():
            assert digest(file) == expected, 'Rewrote existing save or ownership: ' + file

    try:
        client = Client(args.exe.resolve(), run, args.extra.resolve())
        shutil.copytree(args.previous / 'run/saves', run / 'saves', dirs_exist_ok=True)
        profile = configparser.ConfigParser(interpolation=None)
        profile.read(args.previous / 'run/profile.ini', encoding='utf-8')
        profile['scummvm']['autosave_period'] = '15'
        profile['cli-game'].pop('save_slot', None)
        profile['cli-game']['path'] = str(args.data.resolve())
        with (run / 'profile.ini').open('w', encoding='utf-8') as output:
            profile.write(output)
        client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        action('SELECTPRINCE', 'infoscreen-keymap')
        time.sleep(5)
        for session in sessions:
            client.command('session_select', session=session)
            deadline = time.monotonic() + 22
            while time.monotonic() < deadline:
                found = [s for s in rows() if s['session'] == session and s['file'].endswith('-autosave.000')]
                if found:
                    break
                time.sleep(.2)
            else:
                raise AssertionError('Missing new slot-0 autosave for old session')
            save_new()
            preserve()
        current_rows = rows()
        expected_old_payloads = [name for name in old_files if not name.endswith('.json')]
        assert all(any(s['file'] == file and s['session'] in sessions for s in current_rows) for file in expected_old_payloads)
        client.close()
        client = None

        # Both the previous manual .000 and previous autosave .999 can still
        # be loaded, with their original owner and position, after restart.
        for original in old['autosaves']:
            session = original['session']
            for suffix in ('.000', '.999'):
                legacy = original['file'][:-4] + suffix
                handle = next(s['chooser_slot'] for s in current_rows if s['file'] == legacy)
                profile.read(run / 'profile.ini', encoding='utf-8')
                profile['scummvm']['autosave_period'] = '0'
                profile['cli-game']['save_slot'] = str(handle)
                with (run / 'profile.ini').open('w', encoding='utf-8') as output:
                    profile.write(output)
                client = Client(args.exe.resolve(), run, args.extra.resolve(), transcript=root / (legacy + '.jsonl'))
                client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
                time.sleep(2)
                assert client.command('inspect')['session'] == session
                created = save_new()
                assert position(created) == position(legacy)
                preserve()
                current_rows = rows()
                client.close()
                client = None
        result = dict(status='PASS', executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      preserved_files=old_files, sessions=sessions,
                      checks=['new autosave slot 0 per existing session', 'new manual slots 1..99',
                              'all old saves and sidecars byte-identical', 'cold restore old manual 0 and autosave 999 in both sessions'])
        (root / 'receipt.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
        print(json.dumps(result, indent=2))
    finally:
        if client:
            client.abort()


if __name__ == '__main__':
    main()
