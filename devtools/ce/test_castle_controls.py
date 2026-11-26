#!/usr/bin/env python3
"""Native physical-input regression for DOS/ZX Castle original/modern controls."""
import argparse
import hashlib
import json
from pathlib import Path
import time

import struct
import zlib

from test_cli_client import Client


def png_rows(path):
    """Decode native RGB/RGBA captures without optional imaging dependencies."""
    data = path.read_bytes()
    assert data[:8] == b'\x89PNG\r\n\x1a\n'
    offset, compressed = 8, bytearray()
    while offset < len(data):
        size, kind = struct.unpack_from('>I4s', data, offset)
        chunk = data[offset + 8:offset + 8 + size]
        if kind == b'IHDR':
            width, height, depth, color, _, _, interlace = struct.unpack('>IIBBBBB', chunk)
            assert depth == 8 and color in (2, 6) and interlace == 0
            bpp = 3 if color == 2 else 4
        elif kind == b'IDAT':
            compressed.extend(chunk)
        offset += size + 12
    decoded, rows = zlib.decompress(compressed), []
    stride = width * bpp
    prior = bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        method, row = decoded[start], bytearray(decoded[start + 1:start + stride + 1])
        for x in range(stride):
            left = row[x - bpp] if x >= bpp else 0
            up, corner = prior[x], prior[x - bpp] if x >= bpp else 0
            if method == 0:
                predictor = 0
            elif method == 1:
                predictor = left
            elif method == 2:
                predictor = up
            elif method == 3:
                predictor = (left + up) // 2
            else:
                assert method == 4
                estimate = left + up - corner
                predictor = min((left, up, corner), key=lambda v: abs(estimate - v))
            row[x] = (row[x] + predictor) & 255
        rows.append(bytes(row))
        prior = row
    return width, height, bpp, rows


def main():
    parser = argparse.ArgumentParser()
    for name in ('exe', 'data', 'extra', 'artifacts'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--cheats', choices=('off', 'on', 'challenge'), default='off')
    parser.add_argument('--offscreen', action='store_true')
    parser.add_argument('--platform', choices=('dos', 'zx'), required=True)
    parser.add_argument('--mode', choices=('original', 'modern'), required=True)
    parser.add_argument('--inverted', choices=('default', 'true', 'false'), default='default')
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    root = args.artifacts.resolve()
    modern = args.mode == 'modern'
    inverted = args.inverted != 'false'
    client = None

    def key(code, phase=None, flags=0):
        for edge in ([phase] if phase else ('down', 'up')):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0,
                           phase=edge, flags=flags, map_physical=True)
            time.sleep(.04)

    def state():
        return client.command('inspect')['adapter']

    def wait(field, expected, timeout=12):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            current = state()
            if current.get(field) == expected:
                return current
            time.sleep(.05)
        raise AssertionError((field, expected, current))

    def binding(bindings, action):
        return next(b['keys'] for b in bindings if b['id'] == action)

    try:
        client = Client(args.exe.resolve(), root / 'run', args.extra.resolve(), offscreen=args.offscreen)
        config = ('[scummvm]\nautosave_period=0\nconfirm_exit=false\nconsole=false\n'
                  'ce_achievements_challenge_mode=' + ('true' if args.cheats == 'challenge' else 'false') + '\n'
                  'gui_return_to_launcher_at_exit=false\n\n[cli-game]\nengineid=freescape\n'
                  'gameid=castlemaster\nplatform=' + args.platform + '\npath=' + str(args.data.resolve()) +
                  '\ncheck_gamedata=false\n')
        config += ('disable_sensors=true\ndisable_falling=true\nrock_travel=true\nce_cheats_enabled=' +
                   ('false' if args.cheats == 'off' else 'true') + '\n')
        if modern:
            config += 'modern_controls=true\n'
        if args.inverted != 'default':
            config += 'castle_inverted_mouse_y=' + args.inverted + '\n'
        (root / 'run/profile.ini').write_text(config, encoding='utf-8')
        client.launch(args.data.resolve(), args.platform, game='castlemaster', engine='freescape')
        time.sleep(.5)
        key(32)  # Title -> original configuration screen, not the F1 reference.
        time.sleep(.2)
        reference = state()
        assert not reference['reference_open']
        assert reference['modern_controls'] == modern
        assert reference['inverted_mouse_y'] == inverted
        options = reference['game_options']
        assert 'modern_controls' in options and 'castle_inverted_mouse_y' in options, options
        assert 'wasd_controls' not in options and 'invert_y' not in options, options
        assert not set(options) & {'extended_timer', 'disable_demo_mode', 'disable_sensors', 'disable_falling', 'rock_travel'}, options
        assert set(reference['cheat_options']) == {'disable_sensors', 'disable_falling', 'rock_travel'}

        time.sleep(.1)
        client.command('screenshot')
        key(13)
        wait('reference_open', False)
        time.sleep(.2)
        key(ord('1'))
        ready = wait('playing', True)
        assert ready['height'] == 1
        enabled = args.cheats == 'on'
        for field in ('cheats_enabled', 'disable_sensors', 'disable_falling', 'rock_travel', 'rock_travel_bit'):
            assert ready[field] == enabled, (field, ready[field], args.cheats)

        (root / 'ready.json').write_text(json.dumps(ready, indent=2))

        bindings = ready['bindings']
        for action, letter, arrow, field in (('UP', 'w', 273, 'forward'), ('DOWN', 's', 274, 'backward'),
                                              ('LEFT', 'a', 276, 'left'), ('RIGHT', 'd', 275, 'right')):
            code = ord(letter) if modern else arrow
            key(code, 'down')
            assert wait(field, True)[field]
            assert not client.command('inspect')['scummvm_dialog']
            key(code, 'up')
            wait(field, False)
        if modern:
            assert 's' not in binding(bindings, 'SAVE')
            assert 'l' not in binding(bindings, 'LOAD')
            assert 'w' not in binding(bindings, 'WALK')
            assert 'e' in binding(bindings, 'ACTIVATE')
            assert 'TAB' in binding(bindings, 'MENU')
        else:
            assert 's' in binding(bindings, 'SAVE') and 'a' in binding(bindings, 'ACTIVATE')
            assert 'w' in binding(bindings, 'WALK')

        key(ord('f'))
        assert abs(state()['pitch']) < .001
        client.command('input', kind='mouse_move', x=160, y=100, rel_y=-6)
        time.sleep(.05)
        pitch = state()['pitch']
        assert (pitch < 0 if inverted else pitch > 0), (inverted, pitch)
        key(ord('f'))

        if modern:
            key(304, 'down', flags=4)  # Left Shift; real modifier flags.
            assert wait('run_held', True)['step'] == 2
            key(ord('w'), 'down', flags=4)
            wait('forward', True)
            key(ord('w'), 'up', flags=4)
            key(306, 'down', flags=5)  # Ctrl + Shift: crawling takes priority.
            assert wait('crawl_held', True)['height'] == 0
            key(304, 'up', flags=1)
            assert state()['height'] == 0
            key(306, 'up')
            restored = wait('height', 1)
            assert restored['step'] == 1 and not restored['run_held'] and not restored['crawl_held']
            key(306, 'down', flags=1)
            wait('height', 0)
            key(304, 'down', flags=5)
            assert state()['height'] == 0
            key(306, 'up', flags=4)
            assert wait('height', 1)['step'] == 2
            key(304, 'up')
            assert state()['step'] == 1

        # Help remains available in gameplay and cancels held movement/modifiers.
        key(ord('w') if modern else 273, 'down')
        key(282)  # F1
        wait('reference_open', True)
        time.sleep(.1)
        client.command('screenshot')
        first = state()
        assert first['reference_page'] == 0
        assert first['reference_lines'][0] == ('MODERN' if modern else 'ORIGINAL') + ' CONTROLS 1/2'
        key(275)  # Right arrow changes help pages without moving the player.
        second = wait('reference_page', 1)
        assert second['reference_open']
        assert ('MOUSE Y: INVERTED' if inverted else 'MOUSE Y: NORMAL') in second['reference_lines']
        assert 'SAVE F5 LOAD F7' in second['reference_lines']
        assert ('INFO: TAB' if modern else 'INFO: I') in second['reference_lines']
        time.sleep(2.5)  # Let the previous screenshot notification disappear.
        client.command('screenshot')
        captures = sorted((root / 'run/screenshots').glob('*.png'))
        width, height, bpp, startup = png_rows(captures[0])
        # Original graphic assets must survive compositing, including DOS's indexed palette.
        for capture in captures[1:]:
            rw, rh, rbpp, rendered = png_rows(capture)
            assert (rw, rh, rbpp) == (width, height, bpp)
            for y in range(height):
                spans = ((0, width),) if y < height // 7 else ((0, width // 10), (width * 9 // 10, width))
                for left, right in spans:
                    assert startup[y][left*bpp:right*bpp] == rendered[y][left*bpp:right*bpp], (capture, y)
        key(276)
        assert wait('reference_page', 0)['reference_open']
        key(27)
        assert not wait('reference_open', False)['forward']
        key(ord('w') if modern else 273, 'up')
        key(282)
        assert wait('reference_open', True)['reference_page'] == 0
        key(282)
        wait('reference_open', False)

        key(286)  # F5 still opens CE saving directly.
        assert client.command('inspect')['scummvm_dialog']
        key(27)
        time.sleep(.1)
        assert not client.command('inspect')['scummvm_dialog']
        key(288)  # F7 still opens CE loading directly.
        assert client.command('inspect')['scummvm_dialog']
        key(27)
        time.sleep(.1)
        assert not client.command('inspect')['scummvm_dialog']
        client.close()
        client = None
        result = dict(status='PASS', platform=args.platform, modern=modern, inverted=inverted, offscreen=args.offscreen, cheats=args.cheats,
                      executable_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      checks=['game and cheat option separation', 'CE cheat gate and Challenge Mode', 'physical movement mappings', 'mouse-look direction',
                              'hold run/crawl and releases', 'original startup configuration and two-page framed F1 reference', 'original border pixels preserved', 'F5/F7 dialogs'])
        (root / 'receipt.json').write_text(json.dumps(result, indent=2))
        print(json.dumps(result, indent=2))
    finally:
        if client:
            client.abort()


if __name__ == '__main__':
    main()
