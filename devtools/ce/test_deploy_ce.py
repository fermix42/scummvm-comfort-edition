#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise deployment identity and personal-state preservation in fixtures only."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from deploy_ce import ROOT, apply_plan, load_config, package_files, plan, program_file, safe_relative, verify_published_zip


class DeploymentTests(unittest.TestCase):
    def test_private_configuration_requires_independent_targets(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            config = {'backup_root': str(root / 'backups'), 'targets': {
                'test': {'directory': str(root / 'test'), 'executable': 'test.exe'},
                'release': {'directory': str(root / 'release'), 'executable': 'scummvm.exe'}}}
            path = root / 'private.json'
            path.write_text(json.dumps(config))
            targets, backups = load_config(path)
            self.assertEqual(targets['test'], (root / 'test', 'test.exe'))
            self.assertEqual(backups, root / 'backups')
            config['targets']['release']['directory'] = str(root / 'test' / 'nested')
            path.write_text(json.dumps(config))
            with self.assertRaisesRegex(ValueError, 'independent'):
                load_config(path)

    def test_all_distributed_engine_resources_can_be_updated(self):
        spec = importlib.util.spec_from_file_location(
            'layout_packager', ROOT / 'devtools/create_project/scripts/package-window-layout.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        for resource in module.distributed_engine_data(ROOT):
            self.assertTrue(program_file(resource.name), resource.name)

    def make_package(self, root):
        package = root / 'package'
        package.mkdir()
        for name, data in {'scummvm.exe': b'new executable', 'runtime.dll': b'dependency',
                           'engine.dat': b'resource', 'macventure.dat': b'updated Amiga and Macintosh resources',
                           'scummvm.ini': b'fresh default'}.items():
            (package / name).write_bytes(data)
        files = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in package.iterdir()}
        (package / 'BUILD-MANIFEST.json').write_text(json.dumps({'source_sha': 'a' * 40, 'files': files}))
        return package

    def test_test_filename_and_independent_personal_state(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            package = self.make_package(root)
            manifest, files = package_files(package)
            self.assertEqual(manifest['source_sha'], 'a' * 40)
            for key, executable in [('test', 'ScummVM CE Test.exe'), ('release', 'scummvm.exe')]:
                destination = root / key
                destination.mkdir()
                (destination / executable).write_bytes(b'old executable')
                (destination / 'macventure.dat').write_bytes(b'old Macintosh-only resources')
                (destination / 'scummvm.ini').write_text(key + ' personal configuration')
                (destination / 'saves').mkdir()
                (destination / 'saves/campaign.sav').write_text(key + ' save')
                (destination / 'ce-achievements.json').write_text(key + ' achievements')
                (destination / 'ce-playthroughs.json').write_text(key + ' sessions')
                operations = plan(package, destination, executable, files)
                self.assertEqual((destination / executable).read_bytes(), b'old executable')
                apply_plan(operations, root / ('backup-' + key))
                self.assertEqual((destination / executable).read_bytes(), b'new executable')
                self.assertEqual((destination / 'runtime.dll').read_bytes(), b'dependency')
                self.assertEqual((destination / 'engine.dat').read_bytes(), b'resource')
                self.assertEqual((destination / 'macventure.dat').read_bytes(), b'updated Amiga and Macintosh resources')
                resource_backups = list((root / ('backup-' + key)).glob('*macventure.dat'))
                self.assertEqual(len(resource_backups), 1)
                self.assertEqual(resource_backups[0].read_bytes(), b'old Macintosh-only resources')
                self.assertEqual((destination / 'scummvm.ini').read_text(), key + ' personal configuration')
                self.assertEqual((destination / 'saves/campaign.sav').read_text(), key + ' save')
                self.assertEqual((destination / 'ce-achievements.json').read_text(), key + ' achievements')
                self.assertEqual((destination / 'ce-playthroughs.json').read_text(), key + ' sessions')
                backups = list((root / ('backup-' + key)).glob('*' + executable))
                self.assertEqual(len(backups), 1)
                self.assertEqual(backups[0].read_bytes(), b'old executable')

    def test_tampering_and_personal_path_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            package = self.make_package(root)
            (package / 'runtime.dll').write_bytes(b'corrupt')
            with self.assertRaisesRegex(ValueError, 'hash mismatch'):
                package_files(package)
            manifest = json.loads((package / 'BUILD-MANIFEST.json').read_text())
            manifest['files'] = {'scummvm.exe': hashlib.sha256(b'new executable').hexdigest(),
                                 '../outside.ini': 'a' * 64}
            (package / 'BUILD-MANIFEST.json').write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, 'Unsafe manifest'):
                package_files(package)
            manifest['files'].pop('../outside.ini')
            (package / 'personal.sav').write_bytes(b'save')
            manifest['files']['personal.sav'] = hashlib.sha256(b'save').hexdigest()
            (package / 'BUILD-MANIFEST.json').write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, 'non-program'):
                package_files(package)

    def test_unsafe_windows_paths_and_case_collisions(self):
        for name in ('../outside', 'C:/outside', 'doc/NUL.txt', 'doc/trailing.',
                     'doc\\escape', '/absolute', 'doc//alias'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                safe_relative(name)
        with tempfile.TemporaryDirectory() as temp:
            package = self.make_package(Path(temp))
            manifest_path = package / 'BUILD-MANIFEST.json'
            manifest = json.loads(manifest_path.read_text())
            manifest['files']['RUNTIME.DLL'] = manifest['files']['runtime.dll']
            manifest_path.write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, 'Case-colliding'):
                package_files(package)

    def test_official_zip_must_match_entire_extracted_package(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            package = self.make_package(root)
            archive = root / 'official.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                for p in package.iterdir():
                    zipped.write(p, 'official/' + p.name)
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            verify_published_zip(package, archive, digest)
            with self.assertRaisesRegex(ValueError, 'ZIP hash mismatch'):
                verify_published_zip(package, archive, 'f' * 64)
            (package / 'extra.txt').write_text('not published')
            with self.assertRaisesRegex(ValueError, 'member set'):
                verify_published_zip(package, archive, digest)


if __name__ == '__main__':
    unittest.main()
