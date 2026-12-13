#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reproducibly build or verify MacVenture's Macintosh and Amiga engine data."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import zipfile

SOURCES = Path(__file__).resolve().parent
BUNDLE = SOURCES.parents[1] / 'dists/engine-data/macventure.dat'


def resource_files(sources=SOURCES):
    catalog = json.loads((sources / 'resources.json').read_text(encoding='utf-8'))
    files = {}
    for name, expected in catalog['files'].items():
        data = (sources / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError('Resource source checksum mismatch: ' + name)
        files[name] = data
    return files


def archive_bytes(files):
    output = io.BytesIO()
    with zipfile.ZipFile(output, 'w') as archive:
        for name, data in sorted(files.items()):
            entry = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            entry.compress_type = zipfile.ZIP_STORED
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, data)
    return output.getvalue()


def bundle_bytes(sources=SOURCES):
    return archive_bytes(resource_files(sources))


def verify_bundle(path, sources=SOURCES):
    """Reject stale, damaged, incomplete or ambiguous distributed engine data."""
    try:
        with zipfile.ZipFile(path) as archive:
            expected = resource_files(sources)
            if len(archive.infolist()) != len(expected) or set(archive.namelist()) != set(expected):
                raise ValueError('Missing, outdated or duplicate MacVenture archive members')
            for name, data in expected.items():
                if archive.read(name) != data:
                    raise ValueError('Invalid MacVenture archive member: ' + name)
    except (OSError, zipfile.BadZipFile, RuntimeError) as error:
        raise ValueError('Cannot read macventure.dat: ' + str(error)) from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=BUNDLE)
    parser.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    if args.verify:
        verify_bundle(args.output)
        if args.output.read_bytes() != bundle_bytes():
            raise SystemExit('macventure.dat is not the reproducible archive of the checked-in sources')
        print('Verified reproducible Macintosh and Amiga macventure.dat')
        return
    # Sources and all checks are evaluated before replacing the output.
    data = bundle_bytes()
    temporary = args.output.with_suffix('.tmp')
    with temporary.open('xb') as stream:
        stream.write(data)
    try:
        verify_bundle(temporary)
        temporary.replace(args.output)
    finally:
        if temporary.exists():
            temporary.unlink()
    print('Created macventure.dat with preserved Macintosh and versioned Amiga members')


if __name__ == '__main__':
    main()
