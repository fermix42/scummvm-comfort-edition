#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""SQ3 Macintosh inventory/item-description stacking through ordinary input.

Requires installed data and a stationary early-game save with the starting
inventory item. Copies the supplied save into an isolated owned profile. No
game assets or reference images are included. Pillow is used for observation.
"""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import shutil
import sys
import time
from test_cli_client import Client


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ['exe', 'data', 'save', 'root']:
        p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--mode', choices=['default', 'macintoshbw'], default='default')
    p.add_argument('--image-modules', type=Path)
    a = p.parse_args()
    if a.root.exists() and (not a.root.is_dir() or any(a.root.iterdir())):
        p.error('--root must be a fresh empty directory')
    if a.image_modules:
        sys.path.insert(0, str(a.image_modules.resolve()))
    from PIL import Image
    root = a.root.resolve()
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    original_hash = hashlib.sha256(a.save.read_bytes()).hexdigest()
    bootstrap = Client(a.exe.resolve(), root, extra)
    bootstrap.launch(a.data.resolve(), 'macintosh', game='sq3', engine='sci')
    time.sleep(2)
    bootstrap.close()
    ini = configparser.ConfigParser(interpolation=None)
    ini.read(root / 'profile.ini')
    ini.set('cli-game', 'render_mode', a.mode)
    with (root / 'profile.ini').open('w') as output:
        ini.write(output)
    (root / 'saves').mkdir(exist_ok=True)
    copied_save = root / 'saves/cli-game.001'
    shutil.copy2(a.save, copied_save)
    c = Client(a.exe.resolve(), root, extra)

    def key(code, flags=0):
        for phase in ['down', 'up']:
            c.command('input', kind='key', key=code, ascii=code, flags=flags, phase=phase)
            time.sleep(.15)

    def click(x, y):
        c.command('input', kind='mouse_move', x=x, y=y)
        for phase in ['down', 'up']:
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.15)

    def state():
        return c.command('inspect')['adapter']

    def screenshot():
        time.sleep(2.5)
        c.command('screenshot')
        return max((root / 'screenshots').glob('*.png'), key=lambda f: f.stat().st_mtime_ns)

    result = dict(candidate_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(), mode=a.mode)
    try:
        c.launch(a.data.resolve(), 'macintosh', game='sq3', engine='sci')
        time.sleep(3)
        key(111, 1)
        time.sleep(1)
        click(86, 105)  # shared chooser, first manual slot
        key(13)
        time.sleep(2)
        result['restored'] = state()
        key(105, 1)
        time.sleep(1)
        result['inventory'] = state()
        screenshot()
        ui = result['inventory']['mac_application']
        click(ui['content_x'] + 214, ui['content_y'] + 129)
        time.sleep(1)
        result['description'] = state()
        assert result['description']['text_draws'] != result['inventory']['text_draws']
        image = Image.open(screenshot()).convert('RGB')
        # The background inventory title spans this area of the foreground
        # description. A solid bar here indicates the background frame has
        # been composited above the item text. Ordinary glyph runs are short.
        longest = 0
        for y in range(ui['content_y'] + 107, ui['content_y'] + 122):
            run = 0
            for x in range(ui['content_x'] + 184, ui['content_x'] + 294):
                run = run + 1 if image.getpixel((x, y)) == (0, 0, 0) else 0
                longest = max(longest, run)
        result['description_longest_black_run'] = longest
        assert longest < 40, 'background inventory title painted over item description'
        key(13)
        time.sleep(.7)
        result['returned_inventory'] = state()
        screenshot()
        click(ui['content_x'] + 273, ui['content_y'] + 148)  # inventory OK
        time.sleep(1)
        result['closed'] = state()
        screenshot()
        assert all(menu['enabled'] for menu in result['closed']['mac_application']['menus'])
        assert result['closed']['map_query_mismatches'] == 0
        assert result['closed']['room'] == result['restored']['room']
        assert hashlib.sha256(copied_save.read_bytes()).hexdigest() == original_hash
        assert hashlib.sha256(a.save.read_bytes()).hexdigest() == original_hash
        c.close()
        result['exit_code'] = c.process.returncode
        (root.parent / (root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print(json.dumps(dict(mode=a.mode, longest_black_run=longest, exit_code=c.process.returncode)))
    except BaseException:
        (root.parent / (root.name + '-failed.json')).write_text(json.dumps(result, indent=2))
        c.abort()
        raise


if __name__ == '__main__':
    main()
