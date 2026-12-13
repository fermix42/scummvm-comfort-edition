#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify non-destructive legacy Treasure Hunt progress migration."""

import argparse
import gzip
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import migrate_treasurehunt as migration


class MigrationTest(unittest.TestCase):
    artifacts = None

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(dir=self.artifacts)
        self.addCleanup(self.directory.cleanup)
        self.saves = Path(self.directory.name)

    def inventory(self):
        return {p.name: p.read_bytes() for p in self.saves.iterdir()}

    def test_copy_preserves_source_and_unrelated_state(self):
        (self.saves / 'old-disc2-A.thc').write_bytes(gzip.compress(b'progress'))
        (self.saves / 'ce-playthroughs.json').write_bytes(b'unchanged session registry')
        (self.saves / 'old-disc2.s01').write_bytes(b'unmodified legacy snapshot')
        original = self.inventory()
        copies, conflicts = migration.plan_migration(self.saves, ['old-disc2'], 'unified')
        self.assertEqual(conflicts, [])
        self.assertEqual(self.inventory(), original)
        migration.apply_migration(copies)
        self.assertEqual((self.saves / 'unified-A.thc').read_bytes(), original['old-disc2-A.thc'])
        self.assertTrue(all(self.inventory()[name] == data for name, data in original.items()))
        self.assertFalse((self.saves / 'unified.s01').exists())

    def test_conflict_is_reported_without_writes(self):
        (self.saves / 'one-A.bca').write_bytes(b'first player record')
        (self.saves / 'two-A.bca').write_bytes(b'conflicting player record')
        original = self.inventory()
        _, conflicts = migration.plan_migration(self.saves, ['one', 'two'], 'unified')
        self.assertEqual(len(conflicts), 1)
        result = subprocess.run([sys.executable, migration.__file__, '--saves', str(self.saves),
                                 '--from-target', 'one', '--from-target', 'two',
                                 '--to-target', 'unified', '--apply'], capture_output=True, check=False)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.inventory(), original)

    def test_equivalent_compressed_files_are_not_conflicts(self):
        (self.saves / 'old-A.tha').write_bytes(gzip.compress(b'checkpoint', mtime=1))
        (self.saves / 'unified-A.tha').write_bytes(gzip.compress(b'checkpoint', mtime=2))
        original = self.inventory()
        copies, conflicts = migration.plan_migration(self.saves, ['old'], 'unified')
        self.assertEqual((copies, conflicts), ([], []))
        self.assertEqual(self.inventory(), original)

    def test_longest_target_prefix_wins(self):
        (self.saves / 'old-disc2-A.thc').write_bytes(b'checkpoint')
        copies, conflicts = migration.plan_migration(self.saves, ['old', 'old-disc2'], 'unified')
        self.assertEqual(conflicts, [])
        self.assertEqual([p.name for _, p in copies], ['unified-A.thc'])

    def test_oversized_expansion_is_rejected_before_copy(self):
        (self.saves / 'old-A.tha').write_bytes(gzip.compress(b'x' * (migration.MAX_NATIVE_SIZE + 1)))
        original = self.inventory()
        with self.assertRaises(ValueError):
            migration.plan_migration(self.saves, ['old'], 'unified')
        self.assertEqual(self.inventory(), original)

    def test_failed_copy_rolls_back_only_new_files(self):
        (self.saves / 'old-A.tha').write_bytes(b'one')
        (self.saves / 'old-A.thb').write_bytes(b'two')
        original = self.inventory()
        copies, conflicts = migration.plan_migration(self.saves, ['old'], 'unified')
        self.assertEqual(conflicts, [])
        copy = migration.shutil.copyfileobj
        calls = 0

        def fail_second(source, destination):
            nonlocal calls
            calls += 1
            if calls == 2:
                raise OSError('injected copy failure')
            return copy(source, destination)

        with patch.object(migration.shutil, 'copyfileobj', side_effect=fail_second):
            with self.assertRaises(OSError):
                migration.apply_migration(copies)
        self.assertEqual(self.inventory(), original)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--artifacts', required=True, type=Path)
    args, remaining = parser.parse_known_args()
    MigrationTest.artifacts = args.artifacts.resolve()
    MigrationTest.artifacts.mkdir(parents=True, exist_ok=True)
    unittest.main(argv=[__file__, *remaining])
