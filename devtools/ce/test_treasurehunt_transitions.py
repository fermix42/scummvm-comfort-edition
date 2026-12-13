#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native two-disc handoff and restore regression using an assisted hunt-menu seed.

The seed is an owned native root with player A, Disc 1 slot 1, the original
unlock preference and its CE assistance marker. No preceding-hunt completion
or full playthrough is claimed. The source seed is never modified.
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
assert profile.getboolean('cli-game', 'ce_cheats_enabled')
profile.set('cli-game', 'ce_treasure_disc', '1')
with (root / 'profile.ini').open('w') as stream:
    profile.write(stream)
c = Client(exe, root, args.extra)

def state():
    return c.command('inspect')

def advance(n=15):
    return c.command('advance', frames=n)

def click(x, y):
    c.command('input', kind='mouse_move', x=x, y=y)
    advance(2)
    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='down')
    advance(3)
    c.command('input', kind='mouse_button', x=x, y=y, button=1, phase='up')
    return advance(2)

def skip():
    c.command('input', kind='action', map='engine-default', action='SKIP', phase='down')
    advance(2)
    c.command('input', kind='action', map='engine-default', action='SKIP', phase='up')
    return advance(2)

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

def menu_act(s):
    a = s['adapter']
    if a['room'] == 1:
        skip()
    elif a['can_save']:
        click(594, 425)

def play_act(s):
    a = s['adapter']
    if a['room'] == 1:
        skip()
    elif a['user_input'] > 0 and a['movie_frame'] == -1:
        if a['room'] in (49, 50):
            click(34, 35)
        elif a['room'] == 27:
            for x, y in [(409, 252), (485, 257), (151, 390)]:
                c.command('input', kind='mouse_move', x=x, y=y)
                advance(2)
                s = state()
                if s['adapter']['globals'][222] == 619 and s['adapter']['user_input'] > 0:
                    click(x, y)
                    break
try:
    c.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
    s = until(lambda s: s['adapter']['room'] == 48 and s['adapter']['user_input'] > 0, act=menu_act)
    assert s['adapter']['disc'] == 1 and s['cheats']
    owner = s['session']
    click(225, 350)
    advance(60)
    click(260, 224)
    s = until(lambda s: s['adapter']['disc'] == 2, seconds=30)
    print('Disc 2 engine started', flush=True)
    s = until(lambda s: s['adapter']['can_save'], seconds=240, act=play_act)
    assert s['adapter']['disc'] == 2 and s['adapter']['globals'][291] == 4 and (s['session'] == owner)
    room = s['adapter']['room']
    c.command('save', slot=10, description='Controlled Disc 2 native checkpoint')
    print('Disc 2 gameplay save created', room, flush=True)
    c.command('load', slot=1)
    s = until(lambda s: s['adapter']['disc'] == 1 and s['adapter']['can_save'], seconds=30)
    assert s['adapter']['room'] == 4 and s['session'] == owner
    before = (root / 'profile.ini').read_bytes()
    c.command('input', kind='logical', action='treasure_io_fault', phase='handoff')
    assert not c.command('load', slot=10, check=False)['ok']
    s = state()
    assert s['adapter']['disc'] == 1 and s['adapter']['last_handoff_failed'] and (s['session'] == owner)
    assert (root / 'profile.ini').read_bytes() == before
    c.command('load', slot=10)
    s = until(lambda s: s['adapter']['disc'] == 2 and s['adapter']['can_save'], seconds=30)
    assert s['adapter']['room'] == room and s['session'] == owner
    print('Runtime restores passed in both directions', flush=True)
    c.close()
    c = Client(exe, root, args.extra)
    c.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
    until(lambda s: s['adapter']['room'] == 48 and s['adapter']['user_input'] > 0, act=menu_act)
    click(225, 145)
    advance(60)
    click(260, 224)
    s = until(lambda s: s['adapter']['disc'] == 1 and s['adapter']['can_save'], seconds=150, act=play_act)
    assert s['session'] == owner
    c.close()
    c = None
    c = Client(exe, root, args.extra, startup_slot=10)
    c.launch(args.game_data.resolve(), 'windows', game='bluestreasurehunt', engine='scumm')
    s = until(lambda s: s['adapter']['can_save'], seconds=30)
    assert s['adapter']['disc'] == 2 and s['adapter']['room'] == room and (s['session'] == owner)
    c.close()
    c = None
    result = dict(exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), controlled_unlock_fixture=True, complete_playthrough=False, native_handoffs_both_directions=True, runtime_restores_both_directions=True, cold_disc2_restore_over_disc1_preference=True, disc2_room=room, ownership_preserved=True, failed_handoff_preserves_source_and_preferences=True)
    (root.parent / (root.name + '-result.json')).write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result, indent=2), flush=True)
finally:
    if c:
        c.abort()
