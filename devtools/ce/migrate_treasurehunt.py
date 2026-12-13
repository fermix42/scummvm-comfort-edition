#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy legacy Treasure Hunt player/progress files into a chosen existing target.

Original files, profiles, CE session records and conflicting files remain intact.
The default prints a plan; --apply copies only missing, nonconflicting files.
"""

import argparse
import gzip
import io
import json
from pathlib import Path
import re
import shutil


NATIVE_SUFFIXES = {'.nam', '.bca', '.tha', '.thb', '.thc', '.thd'}
MAX_NATIVE_SIZE = 8 * 1024 * 1024


def target_name(value):
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]*', value):
        raise argparse.ArgumentTypeError('Target must contain only letters, digits, _, . or -')
    return value


def contents(path):
    if path.stat().st_size > MAX_NATIVE_SIZE:
        raise ValueError('Native progress file exceeds the supported size')
    data = path.read_bytes()
    if data.startswith(b'\x1f\x8b'):
        with gzip.GzipFile(fileobj=io.BytesIO(data)) as stream:
            data = stream.read(MAX_NATIVE_SIZE + 1)
    if len(data) > MAX_NATIVE_SIZE:
        raise ValueError('Expanded native progress exceeds the supported size')
    return data


def plan_migration(saves, sources, destination):
    saves = saves.resolve(strict=True)
    if not saves.is_dir():
        raise ValueError('Save directory is not a directory')
    existing = {p.name.casefold(): p for p in saves.iterdir()}
    planned = {}
    conflicts = []
    visited = set()
    for target in sorted(set(sources), key=lambda value: (-len(value), value.casefold())):
        prefix = target + '-'
        for source in sorted(saves.iterdir()):
            if not source.name.casefold().startswith(prefix.casefold()) or source.suffix.lower() not in NATIVE_SUFFIXES:
                continue
            if source in visited:
                continue
            visited.add(source)
            if source.is_symlink() or not source.is_file():
                raise ValueError('Native progress source must be a regular file')
            source_contents = contents(source)
            name = destination + '-' + source.name[len(prefix):]
            output = saves / name
            if output.resolve().parent != saves:
                raise ValueError('Destination escapes the save directory')
            key = name.casefold()
            previous = existing.get(key)
            if previous is None and key in planned:
                previous = planned[key][0]
            if previous:
                if previous.is_symlink() or not previous.is_file() or contents(previous) != source_contents:
                    conflicts.append({'source': source.name, 'destination': name})
                continue
            planned[key] = (source, output)
    return list(planned.values()), conflicts


def apply_migration(copies):
    created = []
    try:
        for source, output in copies:
            if output.resolve().parent != source.parent.resolve():
                raise ValueError('Destination escapes the save directory')
            with output.open('xb') as destination:
                created.append(output)
                with source.open('rb') as original:
                    shutil.copyfileobj(original, destination)
            if source.read_bytes() != output.read_bytes():
                raise OSError('Copied progress failed byte verification')
    except BaseException:
        for output in reversed(created):
            output.unlink()
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--saves', required=True, type=Path)
    parser.add_argument('--from-target', required=True, action='append', type=target_name)
    parser.add_argument('--to-target', required=True, type=target_name)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    copies, conflicts = plan_migration(args.saves, args.from_target, args.to_target)
    result = {'copies': [{'source': source.name, 'destination': output.name} for source, output in copies],
              'conflicts': conflicts, 'applied': False}
    if args.apply and not conflicts:
        apply_migration(copies)
        result['applied'] = True
    print(json.dumps(result, indent=2))
    return 1 if conflicts else 0


if __name__ == '__main__':
    raise SystemExit(main())
