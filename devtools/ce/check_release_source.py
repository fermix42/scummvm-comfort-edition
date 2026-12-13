#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check immutable release source with bounded diagnostics; never modify it."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def check_source(root, expected):
    actual = subprocess.check_output(
        ['git', '-C', str(root), 'rev-parse', 'HEAD'], text=True).strip()
    status = subprocess.check_output(
        ['git', '-C', str(root), 'status', '--porcelain=v1'], text=True)
    lines = status.splitlines()
    print('Source HEAD: ' + actual)
    print('Git status entries: ' + str(len(lines)))
    for line in lines[:20]:
        print(repr(line[:240]))
    if len(lines) > 20:
        print('Additional status entries omitted')
    if actual != expected or status.strip():
        raise SystemExit('Release preparation requires the exact clean committed source')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sha', required=True)
    args = parser.parse_args()
    check_source(ROOT, args.sha)


if __name__ == '__main__':
    main()
