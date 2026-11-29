#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native Hoyle deal, stock draw and return-to-selection regression.

Requires Pillow for card-region observations. Uses real game input and scripts;
does not assign cards, mutate globals or require a particular random deal.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import time
from test_cli_client import Client


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exe', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--root', type=Path, required=True)
    p.add_argument('--game', choices=['hoyle1', 'hoyle2'], default='hoyle1')
    p.add_argument('--platform', required=True)
    p.add_argument('--image-modules', type=Path)
    p.add_argument('--deal-seconds', type=int, default=32)
    a = p.parse_args()
    if not 2 <= a.deal_seconds <= 60:
        p.error('--deal-seconds must be between 2 and 60')
    if a.root.exists() and (not a.root.is_dir() or any(a.root.iterdir())):
        p.error('--root must be a fresh empty directory')
    if a.image_modules:
        sys.path.insert(0, str(a.image_modules))
    from PIL import Image
    repo = Path(__file__).resolve().parents[2]
    c = Client(a.exe.resolve(), a.root.resolve(), repo / 'dists/engine-data')

    def key(k, flags=0, ascii=None):
        value = k if ascii is None else ascii
        for phase in ['down', 'up']:
            c.command('input', kind='key', key=k, ascii=value, flags=flags, phase=phase)
            time.sleep(.12)

    def state():
        return c.command('inspect')['adapter']

    def click(x, y):
        s = state()
        x, y = round(x * s['display_width'] / 320), round(y * s['display_height'] / 200)
        ui = s.get('mac_application')
        if ui:
            x, y = x + ui['content_x'], y + ui['content_y']
        c.command('input', kind='mouse_move', x=x, y=y)
        for phase in ['down', 'up']:
            c.command('input', kind='mouse_button', x=x, y=y, button=1, phase=phase)
            time.sleep(.12)

    def shot():
        c.command('screenshot')
        return max((c.root / 'screenshots').glob('*.png'), key=lambda f: f.stat().st_mtime_ns)

    def waste(path):
        im = Image.open(path).convert('RGB')
        s = state()
        ui = s.get('mac_application')
        if ui:
            sx, sy = im.width / ui['width'], im.height / ui['height']
            im = im.crop((round(ui['content_x'] * sx), round(ui['content_y'] * sy),
                          round((ui['content_x'] + s['display_width']) * sx),
                          round((ui['content_y'] + s['display_height']) * sy)))
        box = tuple(round(v * scale) for v, scale in zip((90, 145, 141, 199), (im.width / 320, im.height / 200) * 2))
        pixels = im.crop(box).tobytes()
        return {'light_pixels': sum(min(pixels[i:i + 3]) > 150 for i in range(0, len(pixels), 3)),
                'pixels': len(pixels) // 3}

    try:
        c.launch(a.data.resolve(), a.platform, game=a.game, engine='sci')
        time.sleep(5)
        for _ in range(3 if a.game == 'hoyle1' else 1):
            key(13)
            time.sleep(2)
        selection = state()
        shot()
        click(*( (233, 170) if a.game == 'hoyle1' else (90, 89) ))
        time.sleep(a.deal_seconds)
        dealt = state()
        assert dealt['room'] == (7 if a.game == 'hoyle1' else 1), dealt
        before = waste(shot())
        click(*( (65, 166) if a.game == 'hoyle1' else (57, 166) ))
        time.sleep(3)
        drawn = state()
        after = waste(shot())
        assert after['light_pixels'] - before['light_pixels'] > before['pixels'] / 10, (before, after)
        item = next(m for m in drawn['menu_items'] if 'Start A New Game' in m['text'])
        if item['modifiers'] == 4 and item['key'] < 256:
            key(item['key'], flags=1)
        elif 0x3b00 <= item['key'] <= 0x4400 and not item['key'] & 255:
            key(282 + (item['key'] >> 8) - 0x3b, ascii=0)
        else:
            raise AssertionError('No tested new-game accelerator in this variant')
        time.sleep(1)
        key(13)
        time.sleep(2)
        returned = state()
        shot()
        assert returned['room'] == selection['room'], (selection['room'], returned)
        for s in [dealt, drawn, returned]:
            assert s.get('map_query_mismatches', 0) == 0, s
        c.close()
        result = dict(game=a.game, platform=a.platform,
                      candidate_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),
                      data_identity={f.name: hashlib.sha256(f.read_bytes()).hexdigest()
                                     for f in a.data.iterdir() if f.is_file() and
                                     (f.name.lower() == 'resource.map' or
                                      (f.name.lower().startswith('resource.') and f.suffix[1:].isdigit()))},
                      selection=selection, dealt=dealt, drawn=drawn, returned=returned,
                      waste_before=before, waste_after=after, exit_code=c.process.returncode)
        (c.root.parent / (c.root.name + '-receipt.json')).write_text(json.dumps(result, indent=2))
        print(json.dumps({k: v for k, v in result.items() if k not in ['selection', 'dealt', 'drawn', 'returned', 'data_identity']}))
    except BaseException:
        c.abort()
        raise


if __name__ == '__main__':
    main()
