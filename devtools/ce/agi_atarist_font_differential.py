#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the compiled engine's active 8x8 font with audited original glyphs.

Glyph data stays private. Optionally exclude the existing CE save-dialog arrow
at 0x1a; that exception is explicit and never reported as original equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path

from test_cli_client import Client
from test_kq2_atarist import enter_game


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game', 'original-font', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--allow-dialog-arrow', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    expected = args.original_font.read_bytes()
    assert len(expected) == 2048
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        actual = bytes.fromhex(c.command('agi_fixtures', cases=[{'kind': 'font'}])['results'][0]['bitmap'])
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == 2048
    (args.artifacts / 'active-font.bin').write_bytes(actual)
    different = [char for char in range(256) if expected[char * 8:char * 8 + 8] != actual[char * 8:char * 8 + 8]]
    exceptions = [0x1a] if args.allow_dialog_arrow else []
    unexpected = [char for char in different if char not in exceptions]
    report = {'result': 'MISMATCH' if unexpected else 'PASS', 'glyphs': 256,
              'different_glyphs': different, 'unexpected_glyphs': unexpected,
              'explicit_ce_ui_exceptions': exceptions,
              'original_font_sha256': hashlib.sha256(expected).hexdigest(),
              'active_font_sha256': hashlib.sha256(actual).hexdigest(),
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Glyph bitmap comparison only; layout, rasterization and BIOS text controls separate',
                              'Original font is scoped to the supplied audited emulator TOS and English console']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    if unexpected:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
