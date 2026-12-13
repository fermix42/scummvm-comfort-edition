#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Derive Document nine-patch frames from the bundled scrolling frame.

The Document frame has no zoom control. Preserve all unrelated archive members
when --update-bundle is selected; their source BMPs may differ from the bundle.
"""
import argparse
from pathlib import Path
import struct
import zipfile


def document_frame(data, active):
    """Build the non-zoom frame and even-width arrows without changing markers."""
    if len(data) < 54 or data[:2] != b'BM':
        raise ValueError('Expected a Windows BMP frame')
    offset = struct.unpack_from('<I', data, 10)[0]
    size, width, height, planes, bits, compression = struct.unpack_from('<IiiHHI', data, 14)
    if size != 40 or width != 50 or height != (74 if active else 51) or planes != 1 or bits != 24 or compression:
        raise ValueError('Unexpected scrolling-frame bitmap layout')
    stride = (width * 3 + 3) & ~3
    if offset + stride * height > len(data):
        raise ValueError('Truncated scrolling frame')
    result = bytearray(data)
    if active:
        for y in range(7, 18):
            row = offset + (height - 1 - y) * stride
            stripe = data[row + 10 * 3:row + 11 * 3]
            for x in range(28, 41):
                result[row + x * 3:row + (x + 1) * 3] = stripe
        def pixel(x, y, color):
            position = offset + (height - 1 - y) * stride + x * 3
            result[position:position + 3] = bytes((color, color, color))

        for top, bottom in ((22, 36), (43, 56)):
            for y in range(top, bottom):
                for x in range(33, 47):
                    pixel(x, y, 255)
        for x in range(33, 47):
            pixel(x, 41, 0)
            pixel(x, 42, 255)

        for down, top in ((False, 22), (True, 43)):
            def arrow_pixel(x, y):
                pixel(32 + x, top + (12 - y if down else y), 0)

            for step in range(5):
                arrow_pixel(7 - step, 2 + step)
                arrow_pixel(8 + step, 2 + step)
            for x in (*range(2, 6), *range(10, 14)):
                arrow_pixel(x, 7)
            for y in range(8, 11):
                arrow_pixel(5, y)
                arrow_pixel(10, y)
            for x in range(5, 11):
                arrow_pixel(x, 11)
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    folder = Path(__file__).resolve().parent
    parser.add_argument('--bundle', type=Path, default=folder.parents[1] / 'dists/engine-data/macventure.dat')
    parser.add_argument('--output', type=Path, default=folder)
    parser.add_argument('--update-bundle', action='store_true')
    args = parser.parse_args()
    with zipfile.ZipFile(args.bundle) as archive:
        entries = archive.infolist()
        if len({item.filename for item in entries}) != len(entries):
            raise ValueError('Duplicate archive members')
        contents = {item.filename: archive.read(item) for item in entries}
    frames = {f'Document_{state}.bmp': document_frame(contents[f'ZoomDoc_{state}.bmp'], state == 'act')
              for state in ('act', 'inac')}
    args.output.mkdir(parents=True, exist_ok=True)
    for name, data in frames.items():
        (args.output / name).write_bytes(data)
    if args.update_bundle:
        temporary = args.bundle.with_suffix('.document-tmp.dat')
        created = False
        try:
            with zipfile.ZipFile(temporary, 'x') as archive:
                created = True
                for item in entries:
                    if item.filename not in frames:
                        archive.writestr(item, contents[item.filename])
                for name, data in frames.items():
                    item = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                    item.compress_type = zipfile.ZIP_DEFLATED
                    item.external_attr = 0o644 << 16
                    archive.writestr(item, data)
            with zipfile.ZipFile(temporary) as archive:
                for name, data in contents.items():
                    if name not in frames and archive.read(name) != data:
                        raise ValueError('Unrelated frame changed')
            temporary.replace(args.bundle)
        finally:
            if created and temporary.exists():
                temporary.unlink()
    print('Generated two Document frames; unrelated bundled frames preserved')


if __name__ == '__main__':
    main()
