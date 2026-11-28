#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare every real logic message's wrapped character stream with original.

Original parser/word substitution/line formatter execute. Console preparation
and character output are stubbed; pagination, raster and input waits excluded.
"""
import argparse
import hashlib
import json
from pathlib import Path

from audit_agi_atarist import IDENTITY, init_resource, resource
from agi_atarist_parser_text_differential import capture
from test_cli_client import Client
from test_kq2_atarist import enter_game
from test_kq2_atarist_rng_lifecycle import original_advance


def messages(game):
    disks = [(game / f'kq2st{n}.img').read_bytes() for n in (1, 2)]
    directory = init_resource(disks[0], 3, True)
    result = {}
    for nr in range(len(directory) // 3):
        x, y, z = directory[3 * nr:3 * nr + 3]
        # Original index98 is a non-resource placeholder, not a logic payload.
        if nr == 98 or (x, y, z) == (255, 255, 255):
            continue
        offset = (((x & 63) * 2 + ((y >> 1) & 1)) * 9 + (y >> 2) - 1) * 512 + ((y & 1) << 8) + z
        raw = bytearray(resource(disks[x >> 6 == 2], offset, True))
        start = 2 + int.from_bytes(raw[:2], 'little')
        count = raw[start]
        size = int.from_bytes(raw[start + 1:start + 3], 'little')
        strings = start + 3 + 2 * count
        end = start + 1 + size
        assert strings <= end <= len(raw)
        key = b'Avis Durgan'
        for pos in range(strings, end):
            raw[pos] ^= key[(pos - strings) % len(key)]
        texts = []
        for index in range(count):
            pos = int.from_bytes(raw[start + 3 + 2 * index:start + 5 + 2 * index], 'little')
            if not pos:
                texts.append('')
                continue
            pos += start + 1
            # Some supplied entries point into their offset table immediately
            # before the encrypted string area. Preserve those bytes unchanged;
            # do not silently repair the resource to an assumed empty string.
            assert start + 1 <= pos < end, (nr, index, pos, strings, end, len(raw))
            terminator = raw.index(0, pos, end)
            text = bytes(raw[pos:terminator]).decode('latin1')
            assert '\r' not in text and '\n' not in text, ('Embedded line controls require separate original caller research', nr, index)
            texts.append(text)
        result[nr] = texts
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ('extra', 'game', 'interpreter', 'artifacts'):
        ap.add_argument('--' + name, type=Path, required=True)
    ap.add_argument('--exe', type=Path)
    ap.add_argument('--original-only', action='store_true')
    ap.add_argument('--substitution-words', action='store_true', help='All dictionary spellings in real word-substitution messages')
    args = ap.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=False)
    prg = args.interpreter.read_bytes()
    assert hashlib.sha256(prg).hexdigest() == IDENTITY
    dictionary = init_resource((args.game / 'kq2st1.img').read_bytes(), 2, True)
    corpus = messages(args.game)
    scanned_resources = len(corpus)
    inputs = ('', 'LOOK DOOR', 'LOOK DOOR  ')
    if args.substitution_words:
        words, pos = [], 52
        while dictionary[pos] != 255:
            end = dictionary.index(0, pos)
            words.append(dictionary[pos:end].decode('ascii'))
            pos = end + 3
        assert len(words) == 477
        inputs = tuple(sorted({value for word in words for value in ('look ' + word, 'LOOK ' + word.upper()) if len(value) <= 38}))
    selection = {nr: [index for index, text in enumerate(texts) if not args.substitution_words
                     or any('%' + str(n) in text for n in range(1, 6))] for nr, texts in corpus.items()}
    if args.substitution_words:
        corpus = {nr: texts for nr, texts in corpus.items() if selection[nr]}
    flat = [(nr, index, texts[index]) for nr, texts in corpus.items() for index in selection[nr]]
    # Preserve full original character stream privately; CR->LF is the sole
    # host line-separator normalization, not whitespace/content normalization.
    originals = capture(prg, dictionary, inputs, [text for _, _, text in flat], multiline=True)
    expected = [[text.replace('\r', '\n').encode('latin1').hex() for text in row['substitutions']] for row in originals]
    (args.artifacts / 'original.json').write_text(json.dumps({'inputs': inputs,
        'message_indices': [(nr, index) for nr, index, _ in flat], 'streams_hex': expected,
        'original_interpreter_sha256': IDENTITY,
        'stubbed_helpers': ['console preparation $6c2a', 'console preparation $4c28', 'character sink $570a']}, indent=2) + '\n')
    if args.original_only:
        print(json.dumps({'logic_resources': len(corpus), 'messages': len(flat), 'stream_cases': len(flat) * len(inputs)}))
        return
    assert args.exe
    c = Client(args.exe.resolve(), args.artifacts / 'run', args.extra.resolve())
    actual = []
    try:
        c.launch(args.game.resolve(), 'atari', 'kq2', 'agi')
        enter_game(c)
        before = c.command('inspect')['adapter']
        for value in inputs:
            row = []
            for nr, texts in corpus.items():
                result = c.command('agi_fixtures', cases=[{'kind': 'logic_text', 'resource': nr, 'input': value}])['results']
                assert len(result) == 1 and len(result[0]['strings_hex']) == len(texts)
                row.extend(result[0]['strings_hex'][index] for index in selection[nr])
            actual.append(row)
        after = c.command('inspect')['adapter']
        # The engine resumes normally between requests. Whole-run snapshots
        # need not match; account for native RNG draws as an independent check.
        native_draws = after['st_rng_draws'] - before['st_rng_draws']
        assert native_draws >= 0
        assert after['st_rng_seed'] == original_advance(prg, before['st_rng_seed'], native_draws), 'Fixture leaked RNG state'
        c.close()
    except BaseException:
        c.abort()
        raise
    assert len(actual) == len(expected) == len(inputs)
    assert all(len(row) == len(flat) for row in actual)
    comparisons = [{'input': value, 'logic': nr, 'message_index': index, 'original': want, 'ce': got, 'equal': want == got}
                   for value, wants, row in zip(inputs, expected, actual)
                   for (nr, index, _), want, got in zip(flat, wants, row)]
    failures = [item for item in comparisons if not item['equal']]
    report = {'result': 'MISMATCH' if failures else 'PASS', 'logic_resources': len(corpus),
              'logic_resources_scanned': scanned_resources,
              'logic_resources_with_messages': sum(bool(texts) for texts in corpus.values()),
              'messages': len(flat), 'stream_cases': len(comparisons), 'mismatches': len(failures),
              'input_states': len(inputs), 'substitution_dictionary_matrix': args.substitution_words,
              'first_divergence': failures[0] if failures else None, 'comparisons': comparisons,
              'original_interpreter_sha256': IDENTITY,
              'ce_executable_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'rng_restoration': {'native_draws': native_draws, 'accounted_by_original': True},
              'normal_gameplay_cycles_between_requests': after['cycles_completed'] - before['cycles_completed'],
              'limitations': ['Canonical message corpus or selected real substitution messages; CR->LF normalization only',
                              'Preparation/output stubs exclude original console raster/pagination/waits',
                              'CE production loader/decrypt/formatter/wrapper on detached RAII-restored logic slot',
                              'Gameplay resumes between requests; no whole-run variable/pointer equality claim',
                              'Index98 is a non-resource placeholder; embedded line controls absent in corpus']}
    (args.artifacts / 'summary.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'comparisons'}))
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
