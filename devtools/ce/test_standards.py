#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regression checks for the CE standards gate."""
import unittest
from pathlib import Path
import os
import shutil

from check_standards import changed_ranges, message_errors, source_errors


class StandardsTests(unittest.TestCase):
    def test_commit_subject_and_body(self):
        self.assertEqual(message_errors('SCI: Fix kernel selection\n\nPreserve old saves.\n'), [])
        self.assertTrue(message_errors('Fix something'))
        self.assertTrue(message_errors('INVALIDENGINE: Add something'))
        self.assertTrue(message_errors('SCI: Fix something\nMissing blank line'))
        self.assertTrue(message_errors('SCI: ' + 'x' * 60))
        self.assertEqual(message_errors('NOX: Format save policy'), [])
        self.assertEqual(message_errors('SDL: Fix window placement'), [])

    def test_changed_ranges_ignore_inherited_lines(self):
        self.assertEqual(changed_ranges('old\nsame\n', 'new\nsame\n'), [(1, 1)])
        self.assertEqual(changed_ranges('old\nsame\n', 'same\n'), [])

    def test_license_and_portability(self):
        code = '// SPDX-License-Identifier: GPL-3.0-or-later\nvoid f() {}\n'
        self.assertEqual(source_errors(Path('engines/nox/test.cpp'), '', code, None), [])
        self.assertTrue(source_errors(Path('engines/nox/test.cpp'), '', 'void f() {}', None))
        self.assertTrue(source_errors(Path('engines/nox/test.cpp'), '', code + 'fopen("x", "w");', None))
        self.assertEqual(source_errors(Path('engines/nox/test.cpp'), code + 'fopen("x", "w");\n', code + 'fopen("x", "w");\n// new comment\n', None), [])

    def test_new_header_guard(self):
        code = '// SPDX-License-Identifier: GPL-3.0-or-later\n'
        self.assertTrue(source_errors(Path('engines/nox/example.h'), '', code, None))
        code += '#ifndef NOX_EXAMPLE_H\n#define NOX_EXAMPLE_H\n#endif\n'
        self.assertEqual(source_errors(Path('engines/nox/example.h'), '', code, None), [])

    def test_real_formatter(self):
        formatter = os.environ.get('CLANG_FORMAT') or shutil.which('clang-format-18')
        if not formatter:
            self.skipTest('Set CLANG_FORMAT to run formatter integration')
        code = '// SPDX-License-Identifier: GPL-3.0-or-later\nvoid f(){int café=0;}\n'
        self.assertIn('Changed ranges differ from .clang-format',
                      source_errors(Path('engines/nox/test.cpp'), '', code, formatter))

    def test_upstream_test_conventions(self):
        code = '// SPDX-License-Identifier: GPL-3.0-or-later\n'
        suite = '#include <cxxtest/TestSuite.h>\nclass Fixture : public CxxTest::TestSuite {};\n'
        self.assertEqual(source_errors(Path('test/common/fixture.h'), '', code + suite, None), [])
        self.assertTrue(source_errors(Path('engines/nox/fixture.h'), '', code + suite, None))
        self.assertEqual(source_errors(Path('test/system/null_osystem.cpp'), 'void f();', 'void f() {}', None), [])
        self.assertTrue(source_errors(Path('test/system/null_osystem.cpp'), code, 'void f() {}', None))


if __name__ == '__main__':
    unittest.main()
