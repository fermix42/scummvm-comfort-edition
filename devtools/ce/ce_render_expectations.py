# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare visible console glyph masks with independently reviewed expectations."""
import hashlib
from pathlib import Path


def verify_mask(path, expectation):
    from PIL import Image
    if not expectation.get('original_contract'):
        raise AssertionError('Missing independently reviewed original contract')
    size = tuple(expectation['render_size'])
    bounds = tuple(expectation['bounds'])
    if len(size) != 2 or len(bounds) != 4:
        raise AssertionError('Invalid render expectation geometry')
    with Image.open(Path(path)) as image:
        viewport = image.convert('RGB').resize(size, Image.Resampling.NEAREST).crop(bounds)
        mask = bytes(int(min(pixel) > 180) for pixel in viewport.get_flattened_data())
    if hashlib.sha256(mask).hexdigest() != expectation['mask_sha256']:
        raise AssertionError('Rendered output does not match the reviewed expectation')
    return hashlib.sha256(mask).hexdigest()
