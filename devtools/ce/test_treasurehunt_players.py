#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native second-player creation, legacy-player restore and cold save regression.

Requires an owned native seed with original player A and Disc 1 slot 1. Sends
ordinary game input, including successive original confirmation prompts. Does
not synthesize player records, game scripts, hunt completion or VM variables.
"""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import shutil
import time
from test_cli_client import Client
parser = argparse.ArgumentParser(description=__doc__)
for name in ('exe', 'extra', 'game_data', 'seed', 'root'):
    parser.add_argument('--' + name.replace('_', '-'), required=True, type=Path)
args = parser.parse_args()
exe, root = (args.exe.resolve(strict=True), args.root.resolve())
assert (args.seed / 'ce-test-cli.marker').read_text() == 'ce-test-cli/1\n'
root.mkdir(parents=True, exist_ok=False)
for name in ('profile.ini', 'ce-test-cli.marker'):
    shutil.copyfile(args.seed / name, root / name)
shutil.copytree(args.seed / 'saves', root / 'saves')
profile = configparser.RawConfigParser()
profile.optionxform = str
profile.read(root / 'profile.ini')
profile.set('scummvm', 'autosave_period', '0')
profile.set('cli-game', 'ce_treasure_player', '')
profile.set('cli-game', 'StartupPlayerName', '')
with (root / 'profile.ini').open('w') as stream:
    profile.write(stream)
original_player = {f.name: f.read_bytes() for f in (root / 'saves').glob('cli-game-A.*')}
c = Client(exe, root, args.extra)

def state():
    return c.command('inspect')

def advance(n=15):
    result = c.command('advance', frames=n, check=False)
    return result if result.get('ok') else state()

def click(x, y):
    c.command('input', kind='mouse_move', x=x, y=y)
    advance(15)
    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='down')
    advance(3)
    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='up')
    return advance(15)

def skip():
    c.command('input', kind='action', map='engine-default', action='SKIP', phase='down')
    advance(2)
    c.command('input', kind='action', map='engine-default', action='SKIP', phase='up')
    return advance(15)

def until(predicate, seconds=100, act=None):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        s = state()
        if predicate(s):
            return s
        if act:
            act(s)
        advance(30)
    raise AssertionError({'timeout_state': state()})
try:
    c.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
    until(lambda s: s['adapter']['room'] == 29 and s['adapter']['user_input'] > 0, act=lambda s: skip() if s['adapter']['room'] == 1 else None)
    advance(120)
    c.type_text('bb')
    advance(5)
    click(575, 77)
    advance(10)
    click(550, 430)
    advance(30)
    c.command('screenshot', label='new-player-before-confirm')
    for attempt in range(4):
        for phase in ['down', 'up']:
            c.command('input', kind='key', key=13, ascii=13, phase=phase)
            advance(2)
        advance(60)
        if state()['adapter']['player']:
            break
    until(lambda s: s['adapter']['room'] == 48 and s['adapter']['user_input'] > 0)
    click(225, 145)
    s = until(lambda s: s['adapter']['can_save'], seconds=240, act=lambda s: click(34, 35) if s['adapter']['room'] in (49, 50) and s['adapter']['user_input'] > 0 else None)
    assert s['adapter']['player'] == 'BB', s['adapter']
    owner_a = state()['session']
    assert all(((root / 'saves' / name).read_bytes() == data for name, data in original_player.items()))
    owner_bb = c.command('session_create', title='Native player BB')['session']
    assert owner_bb and owner_bb != owner_a
    c.command('save', slot=20, description='Native second player BB')
    c.command('load', slot=1)
    s = advance(5)
    assert s['adapter']['player'] == 'A' and s['session'] == owner_a
    c.command('load', slot=20)
    s = advance(5)
    assert s['adapter']['player'] == 'BB' and s['session'] == owner_bb
    c.close()
    c = None
    c = Client(exe, root, args.extra, startup_slot=20)
    c.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
    s = until(lambda s: s['adapter']['can_save'])
    assert s['adapter']['player'] == 'BB' and s['session'] == owner_bb
    c.close()
    c = None
    result = dict(exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), native_second_player_creation=True, legacy_player_A_restore=True, player_BB_round_trip=True, cold_player_BB_restore=True, separate_session_owners=True, legacy_player_files_preserved=True, complete_playthrough=False)
    (root.parent / (root.name + '-result.json')).write_text(json.dumps(result, indent=2))
    print(json.dumps(result), flush=True)
finally:
    if c:
        c.abort()
