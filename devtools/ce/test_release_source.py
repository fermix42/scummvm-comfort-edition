#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise source integrity gates against real disposable Git repositories."""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import check_release_source
import prepare_ce_release


class SourceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.git('init', '-q')
        (self.root / 'CE-RELEASE.json').write_text(json.dumps({'version': '0.1.12'}))
        (self.root / 'source.cpp').write_text('int value = 1;\n')
        self.git('add', '.')
        self.git('-c', 'user.name=CE Test', '-c', 'user.email=test@example.invalid',
                 'commit', '-qm', 'Initialize fixture')
        self.sha = self.git('rev-parse', 'HEAD').strip()

    def git(self, *args):
        return subprocess.check_output(['git', '-C', str(self.root), *args], text=True)

    def check(self):
        with contextlib.redirect_stdout(io.StringIO()):
            check_release_source.check_source(self.root, self.sha)

    def reject_both(self):
        with self.assertRaisesRegex(SystemExit, 'exact clean committed source'):
            self.check()
        with patch.object(prepare_ce_release, 'ROOT', self.root), patch(
                'sys.argv', ['prepare_ce_release.py', '--sha', self.sha,
                             '--output', str(self.root / 'package')]):
            with self.assertRaisesRegex(SystemExit, 'exact clean committed source'):
                prepare_ce_release.main()
        self.assertFalse((self.root / 'package').exists())

    def test_clean_source_and_external_tooling(self):
        with tempfile.TemporaryDirectory() as tooling:
            (Path(tooling) / 'tool.txt').write_text('dependency tooling')
            self.check()

    def test_modified_source_rejected_without_discarding(self):
        source = self.root / 'source.cpp'
        source.write_text('int value = 2;\n')
        self.reject_both()
        self.assertEqual(source.read_text(), 'int value = 2;\n')

    def test_staged_source_rejected(self):
        (self.root / 'source.cpp').write_text('int value = 3;\n')
        self.git('add', 'source.cpp')
        self.reject_both()

    def test_untracked_tooling_rejected(self):
        (self.root / 'vcpkg').mkdir()
        (self.root / 'vcpkg/tool.txt').write_text('unexpected tooling')
        self.reject_both()

    def test_wrong_identity_rejected(self):
        self.sha = '0' * 40
        self.reject_both()

    def test_diagnostics_bounded(self):
        for index in range(35):
            (self.root / ('generated-' + str(index))).write_text('unexpected')
        output = io.StringIO()
        with contextlib.redirect_stdout(output), self.assertRaises(SystemExit):
            check_release_source.check_source(self.root, self.sha)
        self.assertIn('Additional status entries omitted', output.getvalue())
        self.assertLessEqual(len(output.getvalue().splitlines()), 23)


if __name__ == '__main__':
    unittest.main(verbosity=2)
