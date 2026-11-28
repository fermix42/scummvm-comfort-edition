#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Recover KQ2's early Atari ST AGI disks from sector-only Pasti v3 STX files.

Accepts the original two-image ZIP. Emits fixed-name raw images for CE's v1
loader, not DOS resources or rewritten scripts. Does not support general STX
track/sector descriptors, fuzzy data, or copy-protection reconstruction.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile


DISK_SIZE = 368640
TRACK_SIZE = 9 * 512
KNOWN_LOGDIR = "bfdb6a066ed6a52e1a4d0554476acb29"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def decode_stx(data):
    """Decode only unambiguous sector-only records; never invent sector data."""
    if len(data) < 16 or data[:4] != b"RSY\0" or struct.unpack_from('<H', data, 4)[0] != 3:
        raise ValueError('Expected a Pasti STX version 3 image')
    count = data[10]
    if count != 80:
        raise ValueError('Expected 80 logical side tracks')
    tracks = {}
    empty = []
    pos = 16
    for _ in range(count):
        if pos + 16 > len(data):
            raise ValueError('Truncated STX track header')
        size, fuzzy, sectors, flags, _, number, _ = struct.unpack_from('<IIHHHBB', data, pos)
        if size < 16 or pos + size > len(data) or number in tracks or number >= 80:
            raise ValueError('Invalid/duplicate STX track')
        if fuzzy:
            raise ValueError('Fuzzy STX data is unsupported')
        if sectors == 9 and flags == 0 and size == 16 + TRACK_SIZE:
            tracks[number] = data[pos + 16:pos + size]
        elif number == 79 and sectors == 0 and flags == 1 and size == 16:
            # This dump explicitly omits the last, unused side track. Its bytes
            # are unavailable, not recovered zeroes. Resource audit below must
            # prove that nothing CE loads references this padded region.
            tracks[number] = bytes(TRACK_SIZE)
            empty.append(number)
        else:
            raise ValueError(f'Unsupported STX track format at track {number}')
        pos += size
    if pos != len(data) or set(tracks) != set(range(80)):
        raise ValueError('Incomplete STX track inventory or trailing bytes')
    return b''.join(tracks[i] for i in range(80)), empty


def resource(raw, offset, padded=False):
    if offset < 0 or offset + 5 > len(raw) or raw[offset:offset + 2] != b'\x12\x34':
        raise ValueError(f'No resource header at {offset:#x}')
    size = int.from_bytes(raw[offset + 3:offset + 5], 'little')
    end = offset + 5 + size
    if end > len(raw) or (padded and end > DISK_SIZE - TRACK_SIZE):
        raise ValueError('Resource extends into missing/truncated data')
    return raw[offset + 5:end]


def init_resource(raw, index, padded):
    init = resource(raw, 4096, padded)
    if len(init) != 80:
        raise ValueError('Unexpected INITDIR size')
    volume, head, track, sector, offset = struct.unpack_from('<BBHHH', init, index * 8)
    if volume > 1 or head > 1 or not 1 <= sector <= 9 or offset >= 512:
        raise ValueError('Invalid INITDIR address')
    position = ((track * 2 + head) * 9 + sector - 1) * 512 + offset
    return resource(raw, position, padded)


def audit(disks, padded):
    a, b = disks
    directories = [init_resource(a, i, padded[0]) for i in range(3, 7)]
    if hashlib.md5(directories[0]).hexdigest() != KNOWN_LOGDIR:
        raise ValueError('Unrecognized Atari ST KQ2 resource directory')
    # Validate the objects and dictionary resources as well as every directory.
    for index in (1, 2):
        init_resource(a, index, padded[0])
    counts = {}
    dangling = []
    for name, directory in zip(('logic', 'picture', 'view', 'sound'), directories):
        counts[name] = 0
        for i in range(len(directory) // 3):
            x, y, z = directory[i * 3:i * 3 + 3]
            if x == y == z == 255:
                continue
            volume = x >> 6
            track = x & 63
            sector = y >> 2
            head = (y >> 1) & 1
            offset = ((y & 1) << 8) | z
            position = ((track * 2 + head) * 9 + sector - 1) * 512 + offset
            if volume > 2 or not 1 <= sector <= 9:
                raise ValueError('Invalid resource address')
            disk = 1 if volume == 2 else 0
            try:
                resource(disks[disk], position, padded[disk])
            except ValueError:
                # Retain this original dangling pointer verbatim, never repair
                # it by guessing or borrowing a resource from another release.
                if (name, i, volume, position) != ('logic', 98, 2, 140844):
                    raise
                dangling.append({'kind': name, 'id': i, 'volume': volume, 'offset': position})
            counts[name] += 1
    return {'logdir_md5': KNOWN_LOGDIR, 'nonempty_references': counts,
            'dangling_references_preserved': dangling}


def extract(source, output):
    with zipfile.ZipFile(source) as archive:
        entries = [e for e in archive.infolist() if e.filename.lower().endswith('.stx')]
        if len(entries) != 2 or any(e.file_size > 2_000_000 for e in entries):
            raise ValueError('Expected exactly two small STX images')
        decoded = []
        for entry in entries:
            data = archive.read(entry)
            raw, empty = decode_stx(data)
            decoded.append((entry.filename, data, raw, empty))
    # Identify disks by their structures, independent of ZIP ordering/names.
    first = [d for d in decoded if d[2][4096:4101] == b'\x12\x34\x01\x50\x00']
    if len(first) != 1:
        raise ValueError('Cannot identify disk A')
    ordered = [first[0], next(d for d in decoded if d is not first[0])]
    if ordered[1][2][:3] != b'\x12\x34\x02':
        raise ValueError('Cannot identify disk B')
    report = audit([d[2] for d in ordered], [bool(d[3]) for d in ordered])
    report['source_zip_sha256'] = digest(Path(source).read_bytes())
    report['disks'] = []
    files = {}
    for number, (name, data, raw, empty) in enumerate(ordered, 1):
        target = f'kq2st{number}.img'
        files[target] = raw
        report['disks'].append({'source': name, 'source_sha256': digest(data),
                                'output': target, 'output_sha256': digest(raw),
                                'padded_missing_tracks': empty})
    files['extraction.json'] = (json.dumps(report, indent=2) + '\n').encode()
    output = Path(output)
    if output.exists() and any(output.iterdir()):
        raise ValueError('Output directory must be empty; existing data is preserved')
    output.mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        with (output / name).open('xb') as stream:
            stream.write(data)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('zip', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(extract(args.zip, args.output), indent=2))
    except (ValueError, OSError, zipfile.BadZipFile) as exc:
        parser.exit(1, f'Extraction failed: {exc}\n')


if __name__ == '__main__':
    main()
