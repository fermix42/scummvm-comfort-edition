#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Legitimate-data Atari ST KQ2 pilot, using only native CLI input/inspection.

Requires disks from extract_kq2_atarist.py. Creates disposable profiles/saves.
No game-state mutation, replacement scripts, or desktop input is used.
"""
import argparse
import hashlib
import json
from pathlib import Path
import time

from test_cli_client import Client


def key(client, code, ascii=0):
    client.command('input', kind='key', key=code, ascii=ascii, phase='down')
    time.sleep(.04)
    client.command('input', kind='key', key=code, ascii=ascii, phase='up')


def text(client, value):
    # The normal prompt samples synthetic keys at logic boundaries. Native
    # string dialogs instead poll events while the logic cycle is blocked.
    if state(client)['inner_loop'] == -1:
        client.type_text(value)
        return
    for char in value:
        key(client, ord(char.lower()), ord(char))


def state(client):
    return client.command('inspect')['adapter']


def wait_for(client, predicate, seconds=15):
    deadline = time.monotonic() + seconds
    last = None
    while time.monotonic() < deadline:
        last = state(client)
        if predicate(last):
            return last
        time.sleep(.05)
    raise AssertionError(f'Native state deadline: {last}')


def ego(current):
    return next(obj for obj in current['objects'] if obj['id'] == 0)


def ready(client):
    return wait_for(client, lambda s: s.get('inner_loop') == -1 and s.get('cycles_completed', 0) > 2)


def enter_game(client):
    title = ready(client)
    assert title['room'] == 97, title
    messages = client.command('resource_messages', logic=97)['messages']
    assert 'VERSION 1.0' in messages
    client.command('screenshot')
    key(client, 13, 13)
    return wait_for(client, lambda s: s['room'] == 1 and s['inner_loop'] == -1 and any(o['id'] == 0 for o in s['objects']))


def say(client, value):
    text(client, value)
    key(client, 13, 13)


def save(client, description):
    say(client, 'save game')
    wait_for(client, lambda s: s['inner_loop'] == 5)
    key(client, 13, 13)
    wait_for(client, lambda s: s['inner_loop'] == 0)
    text(client, description)
    key(client, 13, 13)
    wait_for(client, lambda s: s['inner_loop'] == 6)
    key(client, 13, 13)
    wait_for(client, lambda s: s['inner_loop'] == -1)
    return client.command('saves')


def restore(client):
    say(client, 'restore game')
    wait_for(client, lambda s: s['inner_loop'] == 5)
    key(client, 13, 13)
    wait_for(client, lambda s: s['inner_loop'] == 6)
    key(client, 13, 13)
    return wait_for(client, lambda s: s['inner_loop'] == -1 and s['room'] == 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('exe', 'extra', 'game', 'artifacts'):
        parser.add_argument('--' + option, type=Path, required=True)
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    run = args.artifacts / 'portable'
    summary = {'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest()}
    client = Client(args.exe, run, args.extra)
    try:
        (run / 'profile.ini').write_text(
            '[scummvm]\noriginalsaveload=true\nautosave_period=0\nconfirm_exit=false\n'
            'enable_unsupported_game_warning=false\n'
            '[cli-game]\nengineid=agi\ngameid=kq2\nplatform=atari\n'
            f'path={args.game.resolve()}\ncheck_gamedata=false\n', encoding='utf-8')
        launch = client.launch(args.game, 'atari', 'kq2', 'agi')
        assert launch['platform'] == 'atari' and launch['video_driver'] == 'dummy'
        start = enter_game(client)
        assert start['v1_logics'] == [0, 1, 152, 101]
        client.command('advance', frames=30, timeout=20)
        stable = state(client)
        assert stable['v1_variables'][13] == 0 and stable['v1_variables'][14] == 185
        before = ego(stable)
        key(client, 275)
        client.command('advance', frames=10, timeout=15)
        moving = state(client)
        assert ego(moving)['x'] > before['x'] and ego(moving)['cel'] != before['cel']
        key(client, 275)  # normal toggle-to-stop behavior
        client.command('advance', frames=2)
        client.command('screenshot')
        summary['movement'] = {'before': before, 'after': ego(moving)}
        expected = client.command('resource_messages', logic=152)['messages'][23]
        serial = state(client)['print_serial']
        say(client, 'look tree')
        response = wait_for(client, lambda s: s['print_serial'] > serial and s['last_print'] == expected)
        assert response['inner_loop'] == -1, response
        client.command('screenshot')
        key(client, 275)
        room2 = wait_for(client, lambda s: s['room'] == 2 and s['inner_loop'] == -1, seconds=15)
        key(client, 275)
        client.command('advance', frames=2)
        room2 = state(client)
        assert room2['v1_variables'][2] == 1
        assert ego(room2)['view'] == 0
        client.command('screenshot')
        summary['room2'] = room2
        saved = state(client)
        summary['saves'] = save(client, 'Atari ST v1 room 2')
        assert list((run / 'saves').rglob('*'))
        client.close()
    except BaseException:
        client.abort()
        raise
    client = Client(args.exe, run, args.extra, transcript=args.artifacts / 'cold.jsonl')
    try:
        client.launch(args.game, 'atari', 'kq2', 'agi')
        enter_game(client)
        restored = restore(client)
        assert restored['v1_logics'] == saved['v1_logics']
        assert restored['time_delay'] == saved['time_delay']
        assert ego(restored)['x'] == ego(saved)['x'] and ego(restored)['y'] == ego(saved)['y']
        client.command('screenshot')
        key(client, 275)
        client.command('advance', frames=8)
        continued = state(client)
        assert ego(continued)['x'] > ego(restored)['x']
        summary['cold_restored'] = restored
        summary['continued'] = continued
        client.close()
    except BaseException:
        client.abort()
        raise
    summary['result'] = 'PASS: startup, animation, movement, parser, room change, native save and cold restore'
    (args.artifacts / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(summary['result'])


if __name__ == '__main__':
    main()
