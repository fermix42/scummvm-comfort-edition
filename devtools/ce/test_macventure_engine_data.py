#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Engine-data preservation and stale/corrupt archive packaging regressions."""
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location('macventure_data', ROOT / 'devtools/create_macventure/create_macventure.py')
DATA = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(DATA)


class EngineDataTests(unittest.TestCase):
    def test_reproducible_complete_archive_and_original_mac_names(self):
        first = DATA.bundle_bytes()
        self.assertEqual(first, DATA.bundle_bytes())
        self.assertEqual(first, DATA.BUNDLE.read_bytes())
        DATA.verify_bundle(io.BytesIO(first))
        files = DATA.resource_files()
        self.assertEqual(len(files), 17)
        self.assertEqual(sum(name.endswith('.bmp') and '/' not in name for name in files), 14)
        self.assertEqual(files['amiga/version'], b'1\n')

    def test_missing_outdated_altered_and_duplicate_members_reject(self):
        files = DATA.resource_files()
        for change in ('mac-only', 'version', 'font', 'pointer', 'duplicate'):
            output = io.BytesIO()
            with zipfile.ZipFile(output, 'w') as archive:
                for name, data in files.items():
                    if change == 'mac-only' and name.startswith('amiga/'):
                        continue
                    if ((change == 'version' and name == 'amiga/version') or
                            (change == 'font' and name.endswith('.font')) or
                            (change == 'pointer' and name.endswith('.mvcp'))):
                        data = bytes([data[0] ^ 1]) + data[1:]
                    archive.writestr(name, data)
                if change == 'duplicate':
                    with self.assertWarns(UserWarning):
                        archive.writestr('amiga/version', b'1\n')
            output.seek(0)
            with self.subTest(change=change), self.assertRaises(ValueError):
                DATA.verify_bundle(output)

    def test_amiga_detection_keeps_data_fork_hashing_after_status_promotion(self):
        source = (ROOT / 'engines/macventure/detection.cpp').read_text()
        defaults = next(line for line in source.splitlines() if line.startswith('#define ADGF_DEFAULT'))
        self.assertIn('ADGF_MACRESFORK', defaults)
        amiga = [line for line in source.splitlines() if 'Common::kPlatformAmiga,' in line]
        self.assertEqual(len(amiga), 4)
        for entry in amiga:
            flags = entry.split('Common::kPlatformAmiga,', 1)[1].split('GUIO', 1)[0]
            self.assertNotIn('ADGF_DEFAULT', flags)
            self.assertNotIn('ADGF_MACRESFORK', flags)
            self.assertNotIn('ADGF_UNSTABLE', flags)

    def test_all_truncated_archives_reject(self):
        data = DATA.bundle_bytes()
        for length in (0, 1, 4, len(data) // 2, len(data) - 1):
            with self.subTest(length=length), self.assertRaises(ValueError):
                DATA.verify_bundle(io.BytesIO(data[:length]))

    def test_changed_source_requires_explicit_checksum_review(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            (folder / 'resources.json').write_text('{"files":{"asset":"expected"}}')
            (folder / 'asset').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'source checksum mismatch'):
                DATA.bundle_bytes(folder)


if __name__ == '__main__':
    unittest.main()
