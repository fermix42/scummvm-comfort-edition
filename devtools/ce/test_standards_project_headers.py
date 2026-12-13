# SPDX-License-Identifier: GPL-3.0-or-later
"""Distinguish project window headers from direct Win32 engine dependencies."""
from pathlib import Path
import unittest

from check_standards import source_errors


class ProjectHeaderTests(unittest.TestCase):
    def errors(self, line):
        return source_errors(Path('engines/macventure/probe.cpp'), '',
                             '// SPDX-License-Identifier: GPL-3.0-or-later\n' + line + '\n', None)

    def test_project_window_header_is_portable(self):
        self.assertEqual(self.errors('#include "macventure/windows.h"'), [])

    def test_direct_win32_headers_are_rejected(self):
        for header in ('<windows.h>', '"windows.h"', '<Windows.h>'):
            self.assertTrue(any('portability' in error for error in self.errors('#include ' + header)))

    def test_native_file_api_remains_rejected(self):
        self.assertTrue(any('portability' in error for error in self.errors('fopen("data", "rb");')))


if __name__ == '__main__':
    unittest.main()
