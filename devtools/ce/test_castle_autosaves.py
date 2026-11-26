#!/usr/bin/env python3
"""Exercise real Castle Master timers, session isolation, and autosave restores.

Uses the native pipe controller and installed keymapper, never desktop input.
The 15-second interval belongs only to an owned disposable test profile.
"""
import argparse
import configparser
import gzip
import hashlib
import json
from pathlib import Path
import struct
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser()
    for name in ('exe', 'data', 'extra', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    run = root / 'run'
    client = None

    def action(name, duration=.05):
        client.command('input', kind='action', map='freescape', action=name, phase='down')
        time.sleep(duration)
        client.command('input', kind='action', map='freescape', action=name, phase='up')

    def key(code, physical=False):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0,
                           phase=phase, map_physical=physical)
            time.sleep(.03)

    def click(x, y):
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)

    def saves():
        listed = client.command('saves')['saves']
        for row in listed:
            assert row['display_slot'] == int(row['file'].rsplit('.', 1)[1]), row
            assert row['chooser_slot'] >= 1000, row
        return listed

    def digest(file):
        return hashlib.sha256((run / 'saves' / file).read_bytes()).hexdigest()

    def payload(file, autosave):
        raw = (run / 'saves' / file).read_bytes()
        data = gzip.decompress(raw) if raw[:2] == b'\x1f\x8b' else raw
        header = struct.unpack_from('<I', data, len(data) - 4)[0]
        assert header > 1000, 'Save contains no complete world state'
        assert data[header:header + 6] == b'SVMCR\0'
        label_length = data[header + 17]
        assert data[header + 18 + label_length] == int(autosave)
        return data[:header]

    def position(file, autosave):
        return struct.unpack_from('<Hfff', payload(file, autosave))

    def wait_for(predicate, timeout=22):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            rows = saves()
            found = predicate(rows)
            if found:
                return found
            time.sleep(.2)
        raise AssertionError('Timed out waiting for production autosave timer')

    def manual_save(label=None):
        before = {s['file'] for s in saves()}
        key(286, True)  # F5
        time.sleep(.15)
        assert client.command('inspect')['scummvm_dialog']
        click(100, 100)  # New Save or existing manual slot 1; never the autosave.
        time.sleep(.1)
        if label:
            for ch in label:
                key(ord(ch))
        key(13)
        time.sleep(.2)
        assert not client.command('inspect')['scummvm_dialog']
        created = [s['file'] for s in saves() if s['file'] not in before]
        assert len(created) == 1, created
        assert 1 <= int(created[0][-3:]) <= 99
        return created[0]

    def set_profile(**values):
        profile = configparser.ConfigParser(interpolation=None)
        profile.read(run / 'profile.ini', encoding='utf-8')
        for section, entries in values.items():
            for name, value in entries.items():
                profile[section][name] = str(value)
        with (run / 'profile.ini').open('w', encoding='utf-8') as output:
            profile.write(output)

    try:
        client = Client(args.exe.resolve(), run, args.extra.resolve())
        # The ready event has already established ownership of this empty root.
        (run / 'profile.ini').write_text(
            '[scummvm]\nautosave_period=15\nconfirm_exit=false\nconsole=false\n'
            'gui_return_to_launcher_at_exit=false\nce_achievements_popups_enabled=false\n'
            '\n[cli-game]\nengineid=freescape\ngameid=castlemaster\nplatform=dos\n'
            'check_gamedata=false\nce_playthrough_tracking=true\npath=' + str(args.data.resolve()) + '\n',
            encoding='utf-8')
        client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        client.command('input', kind='action', map='infoscreen-keymap', action='SELECTPRINCE', phase='down')
        client.command('input', kind='action', map='infoscreen-keymap', action='SELECTPRINCE', phase='up')
        time.sleep(5)
        assert not list((run / 'saves').glob('*-autosave.000')), 'Autosaved before the configured interval'
        session_a = client.command('session_create', title='Autosave A')['session']
        auto_a = wait_for(lambda rows: next((s for s in rows if s['session'] == session_a and s['file'].endswith('-autosave.000')), None))
        file_a, hash_a = auto_a['file'], digest(auto_a['file'])
        assert auto_a['description'] == 'Autosave' and auto_a['thumbnail_width'] > 0
        position_a = position(file_a, True)
        manual_a = manual_save('Manual A')
        assert manual_a.endswith('.001')
        manual_a_hash = digest(manual_a)
        payload(manual_a, False)

        session_b = client.command('session_create', title='Autosave B')['session']
        action('UP', .3)
        auto_b = wait_for(lambda rows: next((s for s in rows if s['session'] == session_b and s['file'].endswith('-autosave.000')), None))
        file_b, hash_b = auto_b['file'], digest(auto_b['file'])
        position_b = position(file_b, True)
        assert file_a != file_b and digest(file_a) == hash_a
        assert position_a != position_b, 'Movement did not distinguish saved worlds'
        manual_b = manual_save('Manual B')
        assert manual_b.endswith('.001')
        assert digest(file_b) == hash_b, 'Manual saving overwrote the autosave'

        # Restore B's autosave while B is active, after moving away. The normal
        # pre-load autosave must not replace the file being restored.
        action('UP', .3)
        key(288, True)  # F7; newest session B has its autosave then manual 1.
        time.sleep(.2)
        client.command('screenshot')
        click(100, 140)
        time.sleep(.2)
        assert not client.command('inspect')['scummvm_dialog']
        assert client.command('inspect')['session'] == session_b
        assert digest(file_b) == hash_b, 'Loading replaced its own autosave'
        restored = manual_save()  # Sample restored position through the real serializer.
        assert position(restored, False) == position_b
        manual_b_hash = digest(manual_b)
        wait_for(lambda rows: digest(file_b) != hash_b)
        assert digest(file_a) == hash_a and digest(manual_a) == manual_a_hash
        assert digest(manual_b) == manual_b_hash, 'Periodic autosave overwrote a manual slot'

        # Leave a save dialog open across another deadline. Paused/menu state
        # must not replace the most recent gameplay autosave.
        paused_hash = digest(file_b)
        key(286, True)
        time.sleep(17)
        assert client.command('inspect')['scummvm_dialog']
        assert digest(file_b) == paused_hash, 'Autosaved paused dialog state'
        key(27)
        time.sleep(.2)
        assert not client.command('inspect')['scummvm_dialog']
        rows = saves()
        client.close()
        client = None

        # Cold-load both genuine autosaves. Disable only the disposable test
        # timer so evidence files stay unchanged while restoration is sampled.
        for session, file in ((session_a, file_a), (session_b, file_b)):
            handle = next(s['chooser_slot'] for s in rows if s['file'] == file)
            expected_position = position(file, True)
            expected_hash = digest(file)
            set_profile(scummvm={'autosave_period': 0}, **{'cli-game': {'save_slot': handle}})
            client = Client(args.exe.resolve(), run, args.extra.resolve(), transcript=root / (session[-4:] + '-cold.jsonl'))
            client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
            time.sleep(2)
            assert client.command('inspect')['session'] == session
            client.command('screenshot')
            manual = manual_save()
            assert position(manual, False) == expected_position
            assert digest(file) == expected_hash
            rows = saves()
            client.close()
            client = None

        receipt = dict(status='PASS', executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                       autosaves=[auto_a, auto_b], test_interval_seconds=15,
                       checks=['real periodic timer', 'complete world payload and autosave marker', 'fresh thumbnails',
                               'separate autosave per session', 'manual slots preserved', 'periodic replacement',
                               'same-session restore does not overwrite itself', 'paused dialog deferred',
                               'cold restore of both sessions and saved positions'])
        (root / 'receipt.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
        print(json.dumps(receipt, indent=2))
    finally:
        if client:
            client.abort()


if __name__ == '__main__':
    main()
