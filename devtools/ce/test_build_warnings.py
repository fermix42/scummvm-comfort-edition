#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Warning acceptance must follow identity and source context, never counts."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from check_build_warnings import ROOT, REGISTRY, classify, read_log, review_validity

PROFILE = 'windows-msvc-x64-release'


class WarningTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / 'engines/vendor/core.c'
        self.source.parent.mkdir(parents=True)
        self.source.write_bytes(b'/* synthetic */\nif (table == (address & 0x107))\n{}\n')
        (self.root / 'types.h').write_bytes(b'typedef unsigned short Address;\n')
        (self.root / 'pin.json').write_text('{"commit":"reviewed"}', encoding='utf-8')
        self.registry = {
            'vendors': {'vendor': {'revision_file': 'pin.json', 'revision_key': 'commit',
                                   'revision': 'reviewed', 'sources_sha256_lf': {
                                       path: hashlib.sha256((self.root / path).read_bytes()).hexdigest()
                                       for path in ('engines/vendor/core.c', 'types.h')}}},
            'diagnostics': [{'id': 'known', 'vendor': 'vendor', 'source': 'engines/vendor/core.c',
                             'line': 2, 'code': 'C4389', 'message': "'==': signed/unsigned mismatch",
                             'expression': 'if (table == (address & 0x107))', 'profiles': [PROFILE]}]}
        self.warning = "V:\\engines\\vendor\\core.c(2,9): warning C4389: '==': signed/unsigned mismatch"

    def result(self, text=None, profile=PROFILE):
        return classify(self.warning if text is None else text, self.root, self.registry, profile)

    def test_known_warning_and_repeated_msbuild_summary(self):
        result = self.result('1>' + self.warning + ' [V:\\build\\engine.vcxproj]\n' + self.warning)
        self.assertEqual(result['status'], 'PASS')
        self.assertEqual(len(result['accepted']), 1)
        self.assertEqual(result['accepted'][0]['emissions'], 2)
        self.assertFalse(result['not_observed'])

    def test_new_warning_fails(self):
        self.assertEqual(self.result(self.warning + '\ncl : Command line warning D9002: unknown option')['status'], 'FAIL')

    def test_same_count_different_warning_is_not_accepted(self):
        for changed in (self.warning.replace('C4389', 'C4334'),
                        self.warning.replace('signed/unsigned mismatch', 'changed comparison'),
                        self.warning.replace('core.c', 'other.c'),
                        self.warning.replace('(2,9)', '(3,9)')):
            with self.subTest(changed=changed):
                result = self.result(changed)
                self.assertEqual(result['status'], 'FAIL')
                self.assertEqual(len(result['unreviewed']), 1)

    def test_resolved_or_uncompiled_warning_is_informational(self):
        result = self.result('Build succeeded.\n0 Warning(s)\n')
        self.assertEqual(result['status'], 'PASS')
        self.assertEqual(result['not_observed'], ['known'])

    def test_changed_expression_invalidates_old_acceptance(self):
        self.source.write_bytes(self.source.read_bytes().replace(b'0x107', b'0x103'))
        result = self.result()
        self.assertEqual(result['status'], 'FAIL')
        self.assertIn('vendor', result['invalidated_vendors'])

    def test_changed_type_context_invalidates_old_acceptance(self):
        (self.root / 'types.h').write_text('typedef short Address;\n', encoding='utf-8')
        self.assertEqual(self.result()['status'], 'FAIL')

    def test_vendor_revision_invalidates_even_with_same_warning(self):
        (self.root / 'pin.json').write_text('{"commit":"new"}', encoding='utf-8')
        present = self.result()
        self.assertEqual(present['status'], 'FAIL')
        self.assertFalse(present['not_observed'], 'An invalidated warning still present is not resolved')
        absent = self.result('')
        self.assertEqual(absent['status'], 'PASS')
        self.assertIn('vendor', absent['invalidated_vendors'])
        self.assertEqual(absent['not_observed'], ['known'])

    def test_missing_context_cannot_accept_warning(self):
        (self.root / 'pin.json').unlink()
        self.assertEqual(self.result()['status'], 'FAIL')

    def test_other_build_profile_is_not_accepted(self):
        self.assertEqual(self.result(profile='windows-msvc-x64-debug')['status'], 'FAIL')

    def test_line_endings_do_not_change_reviewed_source_semantics(self):
        self.source.write_bytes(self.source.read_bytes().replace(b'\n', b'\r\n'))
        self.assertEqual(self.result()['status'], 'PASS')

    def test_unrecognized_or_locationless_warning_fails_closed(self):
        for warning in ('source.cpp:2:9: warning: unknown compiler diagnostic',
                        'source.cpp: warning NEWFORMAT: investigate',
                        'LINK : warning LNK4099: missing debug information',
                        "warning C4389: '==': signed/unsigned mismatch"):
            with self.subTest(warning=warning):
                self.assertEqual(self.result(warning)['status'], 'FAIL')

    def test_utf16_msbuild_log(self):
        path = self.root / 'build.log'
        path.write_text(self.warning, encoding='utf-16')
        self.assertEqual(self.result(read_log(path))['status'], 'PASS')

    def test_context_expression_is_required_even_with_matching_fingerprint(self):
        self.registry = copy.deepcopy(self.registry)
        self.registry['diagnostics'][0]['expression'] = 'different expression'
        self.assertEqual(self.result()['status'], 'FAIL')

    def test_cli_exit_status_and_report(self):
        registry = self.root / 'registry.json'
        registry.write_text(json.dumps(self.registry), encoding='utf-8')
        log = self.root / 'build.log'
        output = self.root / 'result.json'
        command = [sys.executable, '-B', str(ROOT / 'devtools/ce/check_build_warnings.py'),
                   '--root', str(self.root), '--registry', str(registry), '--log', str(log),
                   '--output', str(output), '--profile', PROFILE]
        for text, expected in ((self.warning, 0), (self.warning.replace('C4389', 'C9999'), 1), ('', 0)):
            log.write_text(text, encoding='utf-8')
            run = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(run.returncode, expected, run.stderr)
            self.assertEqual(json.loads(output.read_text())['status'], 'FAIL' if expected else 'PASS')
        log.unlink()
        self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)

    def test_real_registry_is_current_and_matches_its_four_records(self):
        registry = json.loads((ROOT / REGISTRY).read_text(encoding='utf-8'))
        self.assertEqual(len(registry['diagnostics']), 4)
        self.assertFalse(review_validity(ROOT, registry))
        lines = [f"{entry['source']}({entry['line']},1): warning {entry['code']}: {entry['message']}"
                 for entry in registry['diagnostics']]
        result = classify('\n'.join(lines), ROOT, registry, PROFILE)
        self.assertEqual(result['status'], 'PASS')
        self.assertEqual(len(result['accepted']), 4)

    def test_review_covers_current_huffman_callers(self):
        registry = json.loads((ROOT / REGISTRY).read_text(encoding='utf-8'))
        guarded = registry['vendors']['libchdr']['sources_sha256_lf']
        for path in (ROOT / 'engines/snatcher/libchdr/src').glob('*.c'):
            if 'create_huffman_decoder(' in path.read_text(encoding='utf-8'):
                self.assertIn(path.relative_to(ROOT).as_posix(), guarded,
                              'New decoder callers require warning context review')

    def test_nuked_original_hashes_match_after_documented_eol_normalization(self):
        base = ROOT / 'engines/snatcher/nuked_opn2'
        upstream = json.loads((base / 'UPSTREAM.json').read_text(encoding='utf-8'))
        for name, expected in upstream['files_sha256'].items():
            with self.subTest(name=name):
                data = (base / name).read_bytes().replace(b'\r\n', b'\n')
                self.assertEqual(hashlib.sha256(data).hexdigest(), expected)


if __name__ == '__main__':
    unittest.main()
