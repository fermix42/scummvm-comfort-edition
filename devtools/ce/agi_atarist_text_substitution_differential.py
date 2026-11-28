#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare fixed one-line original message substitutions with CE formatter."""
import argparse
import hashlib
import json
from pathlib import Path

from audit_agi_atarist import IDENTITY, init_resource
from agi_atarist_parser_text_differential import capture
from test_cli_client import Client
from test_kq2_atarist import enter_game

TEMPLATES = ('%1', '%2', '%3', '%4', '%5', '[%1:%2:%3:%4:%5]',
             '%v20', '%w1', 'A%%B', '\\%1', '%6', '%x', '100% done', 'literal')
INPUTS = ('look', 'LOOK', 'look door', 'LOOK DOOR', 'get golden key', 'get quux',
          'get quux door', 'take the golden key', 'examine blue door', 'abracadabra  ',
          '  LOOK   door  ', 'take sword', 'look blue door', 'look door tree sun moon', '')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    dictionary = init_resource((args.game / 'kq2st1.img').read_bytes(), 2, True)
    expected = capture(prg, dictionary, INPUTS, TEMPLATES)
    (args.artifacts / 'original.json').write_text(json.dumps({'inputs': INPUTS, 'templates': TEMPLATES,
        'results': expected, 'original_interpreter_sha256': IDENTITY,
        'stubbed_boundary': 'Character output $570a; parser, substitution $4ae0 and formatter $4c52 execute'}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'substitution_cases': len(INPUTS) * len(TEMPLATES)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        actual = c.command('agi_fixtures', cases=[{'kind': 'text_substitution', 'input': text} for text in INPUTS])['results']
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(INPUTS)
    assert all(len(item['strings']) == len(TEMPLATES) for item in actual)
    comparisons = [{'input': text, 'template': template, 'original': want, 'ce': got, 'equal': want == got}
                   for text, original, compiled in zip(INPUTS, expected, actual)
                   for template, want, got in zip(TEMPLATES, original['substitutions'], compiled['strings'])]
    failures = [r for r in comparisons if not r['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'cases': len(comparisons), 'mismatches': len(failures),
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'limitations': ['Fixed one-line templates; original asserts next-line pointer null',
                              'Substitution result only; no full wrapping, pagination or raster comparison',
                              'Recognized/unknown inputs, case and trailing spaces; original partial-word pointers included']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
