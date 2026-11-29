#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression checks for the CE standards gate."""
import unittest
from pathlib import Path

from check_standards import changed_ranges, message_errors, source_errors


class StandardsTests(unittest.TestCase):
    def test_commit_subject_and_body(self):
        self.assertEqual(message_errors('SCI: Fix kernel selection\n\nPreserve old saves.\n'), [])
        self.assertTrue(message_errors('Fix something'))
        self.assertTrue(message_errors('INVALIDENGINE: Add something'))
        self.assertTrue(message_errors('SCI: Fix something\nMissing blank line'))
        self.assertTrue(message_errors('SCI: ' + 'x' * 60))
        self.assertEqual(message_errors('NOX: Format save policy'), [])

    def test_changed_ranges_ignore_inherited_lines(self):
        self.assertEqual(changed_ranges('old\nsame\n', 'new\nsame\n'), [(1, 1)])
        self.assertEqual(changed_ranges('old\nsame\n', 'same\n'), [])

    def test_license_and_portability(self):
        code = '// SPDX-License-Identifier: GPL-3.0-or-later\nvoid f() {}\n'
        self.assertEqual(source_errors(Path('engines/nox/test.cpp'), '', code, None), [])
        self.assertTrue(source_errors(Path('engines/nox/test.cpp'), '', 'void f() {}', None))
        self.assertTrue(source_errors(Path('engines/nox/test.cpp'), '', code + 'fopen("x", "w");', None))
        self.assertEqual(source_errors(Path('engines/nox/test.cpp'), code + 'fopen("x", "w");\n', code + 'fopen("x", "w");\n// new comment\n', None), [])


if __name__ == '__main__':
    unittest.main()
