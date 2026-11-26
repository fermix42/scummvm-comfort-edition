#!/usr/bin/env python3
"""Castle DOS EGA session isolation using native input and real save dialogs.

Requires the Castle Master archive's extracted DOS files. All writes belong to
the supplied disposable artifacts directory; no desktop input is sent.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import time

from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--extra', type=Path, required=True)
    parser.add_argument('--artifacts', type=Path, required=True)
    parser.add_argument('--shortcuts', action='store_true', help='Exercise physical F5/F7 mappings directly from gameplay')
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    run = root / 'run'
    client = None

    def action(name, keymap='freescape'):
        client.command('input', kind='action', map=keymap, action=name, phase='down')
        time.sleep(.05)
        client.command('input', kind='action', map=keymap, action=name, phase='up')

    def click(x, y):
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', button=1, x=x, y=y, phase=phase)

    def function_key(key):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=key, phase=phase, map_physical=True)
            time.sleep(.05)

    def save(label):
        if args.shortcuts:
            function_key(286)  # F5, translated by the installed keymapper.
        else:
            action('MENU')
            time.sleep(.1)
            action('SAVE', 'infoscreen-keymap')
        time.sleep(.2)
        assert client.command('inspect')['scummvm_dialog']
        click(100, 100)  # New Save tile, 640x480 native overlay.
        time.sleep(.1)
        for ch in label:
            for phase in ('down', 'up'):
                client.command('input', kind='key', key=ord(ch.lower()), ascii=ord(ch), phase=phase)
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=13, ascii=13, phase=phase)
        time.sleep(.3)
        assert not client.command('inspect')['scummvm_dialog']
        if not args.shortcuts:
            action('SKIP')  # Close the game's information menu.
        time.sleep(.6)  # A release consumed by the dialog must not reopen it.
        assert not client.command('inspect')['scummvm_dialog']
        time.sleep(.1)
        listed = client.command('saves')['saves']
        for row in listed:
            assert row['display_slot'] == int(row['file'].rsplit('.', 1)[1]), row
            assert row['chooser_slot'] >= 1000, row
        return listed

    def digest(file):
        return hashlib.sha256((run / 'saves' / file).read_bytes()).hexdigest()

    try:
        client = Client(args.exe.resolve(), run, args.extra.resolve())
        client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        action('SKIP')
        time.sleep(1)
        action('SELECTPRINCE', 'infoscreen-keymap')
        time.sleep(5)
        session_a = client.command('session_create', title='Castle A')['session']
        first = save('Castle A')
        assert len(first) == 1 and first[0]['session'] == session_a, first
        file_a = first[0]['file']
        hash_a = digest(file_a)
        session_b = client.command('session_create', title='Castle B')['session']
        assert session_a != session_b
        action('UP')
        both = save('Castle B')
        assert len(both) == 2, both
        assert {s['session'] for s in both} == {session_a, session_b}, both
        assert all(s['file'].endswith('.001') and s['display_slot'] == 1 for s in both), both
        assert digest(file_a) == hash_a, 'Session B overwrote Session A'
        assert all(s['thumbnail_width'] > 0 and s['thumbnail_height'] > 0 for s in both)
        client.command('screenshot')
        client.close()
        client = None

        # A genuine older-format filename remains a readable, untracked save.
        legacy = run / 'saves' / 'cli-game.005'
        shutil.copy2(run / 'saves' / file_a, legacy)
        legacy_hash = hashlib.sha256(legacy.read_bytes()).hexdigest()
        profile = run / 'profile.ini'
        original_profile = profile.read_text(encoding='utf-8')
        load_a = next(s['chooser_slot'] for s in both if s['file'] == file_a)
        profile.write_text(original_profile.replace('[cli-game]', '[cli-game]\nsave_slot=' + str(load_a)), encoding='utf-8')
        client = Client(args.exe.resolve(), run, args.extra.resolve(), transcript=root / 'cold.jsonl')
        client.launch(args.data.resolve(), 'dos', game='castlemaster', engine='freescape')
        time.sleep(2)
        state = client.command('inspect')
        assert state['session'] == session_a, state
        after = client.command('saves')['saves']
        assert len(after) == 3, after
        legacy_row = next(s for s in after if s['file'] == 'cli-game.005')
        assert legacy_row['session'] == '' and legacy_row['display_slot'] == 5
        client.command('screenshot')
        # The load chooser defaults to the newest session, B, even while A
        # is active. Its row must still load B's file and restore B's owner.
        if args.shortcuts:
            function_key(288)  # F7, translated by the installed keymapper.
        else:
            action('MENU')
            time.sleep(.1)
            action('LOAD', 'infoscreen-keymap')
        time.sleep(.2)
        client.command('screenshot')
        click(100, 140)
        time.sleep(.2)
        loaded = client.command('inspect')
        assert not loaded['scummvm_dialog'] and loaded['session'] == session_b, loaded
        if not args.shortcuts:
            action('SKIP')
        time.sleep(.6)
        assert not client.command('inspect')['scummvm_dialog']
        client.close()
        client = None
        assert hashlib.sha256(legacy.read_bytes()).hexdigest() == legacy_hash
        receipt = dict(status='PASS', executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                       sessions=[session_a, session_b], saves=after, physical_shortcuts=args.shortcuts,
                       checks=['real save dialogs', 'manual slot 1 in two sessions', 'first save preserved',
                               'thumbnails', 'cold load restores saved session', 'legacy save retained',
                               'load chooser restores another session'])
        (root / 'receipt.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
        print(json.dumps(receipt, indent=2))
    finally:
        if client:
            client.abort()


if __name__ == '__main__':
    main()
