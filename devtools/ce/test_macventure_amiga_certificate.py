#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the native Amiga certificate component without replaying a game.

The explicit presentation fixture is not a winning route or an ending-transition
test. Editing uses ordinary input; captures and exported image pixels verify the
result independently of an editor's diagnostic text.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import time

from PIL import Image

from test_cli_client import Client


def pdf_image(path):
    data = path.read_bytes()
    match = re.search(rb'4 0 obj\n.*?/Width (\d+) /Height (\d+).*?/Length (\d+) >>\nstream\n', data)
    if not match:
        raise AssertionError('Missing native RGB certificate image')
    width, height, size = map(int, match.groups())
    if size != width * height * 3:
        raise AssertionError('Unexpected certificate image size')
    return Image.frombytes('RGB', (width, height), data[match.end():match.end() + size])


def certificate_background(data_root):
    paths = list(data_root.rglob('diploma'))
    if len(paths) != 1:
        raise AssertionError('Expected one installed certificate asset')
    data = paths[0].read_bytes()
    offset = 12
    while offset + 8 <= len(data):
        size = int.from_bytes(data[offset + 4:offset + 8], 'big')
        if data[offset:offset + 4] == b'CMAP' and size >= 3:
            return tuple((value >> 4) * 17 for value in data[offset + 8:offset + 11])
        offset += 8 + size + (size & 1)
    raise AssertionError('Missing certificate palette')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--game', required=True,
                        choices=('deja_vu', 'deja_vu2', 'shadowgate', 'uninvited'))
    parser.add_argument('--requires-click', action='store_true')
    parser.add_argument('--expect-legacy-editor', action='store_true')
    parser.add_argument('--expected-resources', type=Path,
                        help='Independent private expectation directory; never mounted by CE')
    args = parser.parse_args()
    expectations = args.expected_resources or args.data
    if args.root.exists() and any(args.root.iterdir()):
        parser.error('--root must be fresh and empty')
    bounds = struct.unpack('>4H', (expectations / 'diploma-layout').read_bytes()[:8])
    exe = args.exe.resolve()
    client = Client(exe, args.root, Path(__file__).resolve().parents[2] / 'dists/engine-data')
    (client.root / 'profile.ini').write_text(
        '[scummvm]\nautosave_period=0\nconfirm_exit=false\n'
        'enable_unsupported_game_warning=false\ndisable_saved_screenshot_osd=true\n'
        '\n[cli-game]\nengineid=macventure\nplatform=amiga\ncheck_gamedata=false\n'
        'gameid=' + args.game + '\npath=' + str(args.data.resolve()) + '\n')
    result = dict(game=args.game, scope='Native certificate presentation fixture; no gameplay completion',
                  exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), checks=[], editor_failures=[])

    def state():
        return client.command('inspect')['adapter']

    def click(x, y):
        client.command('input', kind='mouse_move', x=x, y=y)
        for phase in ('down', 'up'):
            client.command('input', kind='mouse_button', button=1, phase=phase, x=x, y=y)
        time.sleep(.1)

    def key(code):
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=code, ascii=code if code < 128 else 0, phase=phase)

    def text(value):
        for char in value:
            key(ord(char))

    def clear():
        key(279)
        for unused in range(33):
            key(8)

    def capture(label):
        client.command('input', kind='mouse_move', x=0, y=0)
        time.sleep(.2)
        client.command('screenshot', label=label)
        path = sorted((client.root / 'screenshots').glob('*.png'))[-1]
        with Image.open(path) as image:
            return image.convert('RGB').resize((320, 200), Image.Resampling.NEAREST)

    def snapshot(current):
        return {name: current[name] for name in
                ('object_attributes_signed16', 'globals_signed16', 'game_state')}

    def export():
        before = set((client.root / 'saves').glob('*-certificate-*.pdf'))
        button = next(item for item in state()['interface']['dialog']['elements'] if item['text'] == 'Print')
        click(button['x'] + button['width'] // 2, button['y'] + button['height'] // 2)
        deadline = time.monotonic() + 10
        while not (set((client.root / 'saves').glob('*-certificate-*.pdf')) - before):
            assert time.monotonic() < deadline, 'Certificate export did not finish'
            time.sleep(.1)
        paths = set((client.root / 'saves').glob('*-certificate-*.pdf')) - before
        assert len(paths) == 1
        time.sleep(.2)
        key(13)
        return pdf_image(paths.pop())

    try:
        client.launch(args.data.resolve(), 'amiga', args.game, engine='macventure')
        deadline = time.monotonic() + 60
        while True:
            current = state()
            if current['save_allowed']:
                break
            if current['click_to_continue']:
                panel = next(item for item in current['interface']['windows'] if item['reference'] == 128)
                left, top, right, bottom = panel['inner_bounds']
                click((left + right) // 2, (top + bottom) // 2)
            assert time.monotonic() < deadline, 'No idle setup boundary'
            time.sleep(.1)
        before = snapshot(current)
        client.command('save', slot=1, description='Certificate component baseline')
        response = client.command('macventure_certificate_fixture')
        assert response['scope'] == 'certificate_presentation_fixture' and not response['gameplay_completion']
        assert snapshot(state()) == before, 'Presentation fixture changed gameplay state'
        assert not state()['save_allowed']
        assert not client.command('save', slot=2, description='Must reject', check=False)['ok']
        assert not client.command('load', slot=1, check=False)['ok']
        assert not (client.root / 'saves/cli-game.002').exists()
        result['checks'].append('Fixture preserves gameplay state and blocks save/load')
        blank = capture('certificate-blank')
        text('Q')
        unfocused = capture('before-field-click')
        if args.requires_click and blank.crop(bounds).tobytes() != unfocused.crop(bounds).tobytes():
            result['editor_failures'].append('Typing before field activation changed the field')
        clear()
        click((bounds[0] + bounds[2]) // 2, (bounds[1] + bounds[3]) // 2)
        text('ABCD')
        at_end = capture('name-at-end')
        expected_background = certificate_background(args.data)
        pixel = at_end.getpixel((bounds[0], bounds[1]))
        if max(abs(first - second) for first, second in zip(pixel, expected_background)) > 8:
            result['editor_failures'].append('Certificate background differs from its Amiga display palette')
        key(276)
        at_left = capture('name-cursor-left')
        if at_end.crop(bounds).tobytes() == at_left.crop(bounds).tobytes():
            result['editor_failures'].append('Left has no visible cursor feedback')
        key(8)
        text('X')
        edited = capture('interior-edited-name')
        edited_pdf = export()
        click((bounds[0] + bounds[2]) // 2, (bounds[1] + bounds[3]) // 2)
        clear()
        text('ABXD')
        key(276)
        expected = capture('direct-expected-name')
        expected_pdf = export()
        if edited.crop(bounds).tobytes() != expected.crop(bounds).tobytes():
            result['editor_failures'].append('Rendered interior edit differs from direct ABXD')
        if edited_pdf.tobytes() != expected_pdf.tobytes():
            result['editor_failures'].append('Exported interior edit differs from direct ABXD')
        field = expected_pdf.crop(bounds)
        points = [(x, y) for y in range(field.height) for x in range(field.width)
                  if max(field.getpixel((x, y))) < 64]
        if points:
            first, last = min(x for x, y in points), max(x for x, y in points)
            if abs((first + last) / 2 - ((field.width // 8) * 8 - 1) / 2) > 2:
                result['editor_failures'].append('Exported name is not centered in the field')
        else:
            result['editor_failures'].append('No readable exported name pixels')
        assert snapshot(state()) == before, 'Certificate input changed underlying gameplay state'
        result['checks'].append('Captured ordinary editing and two native PDF image payloads')
        result['result'] = ('REPRODUCED' if result['editor_failures'] else 'BASELINE_CLEAN') if args.expect_legacy_editor else ('FAIL' if result['editor_failures'] else 'PASS')
    except BaseException as error:
        result.update(result='FAIL', error=repr(error))
        raise
    finally:
        try:
            if client.process.poll() is None:
                client.close()
        finally:
            result['exit_code'] = client.process.poll()
            (client.root / 'certificate-result.json').write_text(json.dumps(result, indent=2) + '\n')
            print(result, flush=True)
    assert result['exit_code'] == 0
    assert result['result'] == ('REPRODUCED' if args.expect_legacy_editor else 'PASS')


if __name__ == '__main__':
    main()
