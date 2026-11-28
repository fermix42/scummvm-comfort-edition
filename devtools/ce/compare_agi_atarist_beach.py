#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare a native room-1 screenshot with an original CPU picture plane.

Requires Pillow. Excludes recorded object rectangles and the mouse cursor.
This compares palette indices, not RGB or sprite/transition fidelity.
"""
import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('audit', 'screenshot', 'state', 'picture', 'output'):
        parser.add_argument('--' + arg, type=Path, required=True)
    args = parser.parse_args()
    assert not args.output.exists(), 'Output must be new'
    audit = json.loads(args.audit.read_text())
    state = json.loads(args.state.read_text())['samples'][-1]
    assert state['room'] == 1
    picture = args.picture.read_bytes()
    assert len(picture) == 160 * 168
    original = next(p for p in audit['original_picture_renders']['pictures'] if p['resource'] == 1)
    assert hashlib.sha256(picture).hexdigest() == original['visual_sha256']
    image = Image.open(args.screenshot).convert('RGB')
    assert image.width == 640 and image.height in (400, 480)
    palette = [[channel * 255 // 7 for channel in row['ce_rgb3']] for row in audit['palette']]
    colors = image.getcolors(100000)
    assert colors is not None
    indices = {color: min(range(16), key=lambda i: sum((palette[i][c] - color[c]) ** 2 for c in range(3)))
               for _, color in colors}
    views = {v['resource']: v for v in audit['views']['resources']}
    # The CLI cursor starts at the top left. Keep this explicit rather than
    # masking pixels based on mismatches found during comparison.
    masks = [(0, 0, 10, 16)]
    for obj in state['objects']:
        cel = views[obj['view']]['loops'][obj['loop']][obj['cel']]
        masks.append((obj['x'], obj['y'] - cel['height'] + 1,
                      obj['x'] + cel['width'] - 1, obj['y']))
    compared, mismatches = 0, []
    for y in range(168):
        for x in range(160):
            if any(left <= x <= right and top <= y <= bottom for left, top, right, bottom in masks):
                continue
            compared += 1
            actual = indices[image.getpixel((x * 4 + 1, int((y + .5) * image.height / 200)))]
            expected = picture[y * 160 + x]
            if actual != expected:
                mismatches.append([x, y, expected, actual])
    result = {'result': 'MISMATCH' if mismatches else 'PASS', 'compared_pixels': compared,
              'excluded_rectangles': masks, 'mismatches': mismatches,
              'method': 'Aspect-normalized palette indices; background only',
              'input_sha256': {str(p): hashlib.sha256(p.read_bytes()).hexdigest()
                               for p in (args.audit, args.screenshot, args.state, args.picture)}}
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({'result': result['result'], 'compared': compared, 'mismatches': len(mismatches)}))
    if mismatches:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
