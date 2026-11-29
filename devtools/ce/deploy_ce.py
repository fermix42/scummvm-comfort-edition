#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plan or apply a manifest-verified CE refresh without deleting personal data."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[2]
# These are developer presets, not owner configuration to overwrite.
SKIP = {'scummvm.ini', 'window-layout-test.ini', 'Start window layout test.cmd',
        'WINDOW-LAYOUT-TEST.txt'}
BUNDLED_DATA = {'got.aud', 'got.gfx', 'grim-patch.lab', 'monkey4-patch.m4b',
                'queen.tbl', 'sky.cpt'}
ROOT_TEXT = {'AUTHORS', 'COPYING', 'COPYRIGHT', 'README.md', 'UPSTREAM-README.md',
             'NEWS.md', 'FORK-CHANGES.md', 'CE-RELEASE.json', 'RELEASE-NOTES.md',
             'SOURCE-COMMIT.txt', 'GOOKA-CREDITS.txt', 'VALIDATION-SUMMARY.json',
             'VERSION.txt', 'ENGINES.txt', 'window-layout-reference.rst'}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def safe_relative(name):
    relative = PurePosixPath(name)
    reserved = {'CON', 'PRN', 'AUX', 'NUL',
                *(f'COM{i}' for i in range(1, 10)),
                *(f'LPT{i}' for i in range(1, 10))}
    if (not name or relative.is_absolute() or '..' in relative.parts or
            str(relative) != name or '\\' in name or ':' in name or
            any(part.endswith(('.', ' ')) or part.split('.')[0].upper() in reserved
                for part in relative.parts)):
        raise ValueError('Unsafe manifest path: ' + name)
    return relative


def no_links(path):
    for current in (path, *path.parents):
        if current.is_symlink() or getattr(current, 'is_junction', lambda: False)():
            raise ValueError('Symlink/junction is not a deployment path: ' + str(current))


def load_config(path):
    no_links(path.absolute())
    config = json.loads(path.read_text(encoding='utf-8-sig'))
    targets = {}
    for key in ('test', 'release'):
        entry = config['targets'][key]
        directory = Path(entry['directory'])
        executable = entry['executable']
        relative = safe_relative(executable)
        if not directory.is_absolute() or len(relative.parts) != 1 or relative.suffix.lower() != '.exe':
            raise ValueError('Configuration requires an absolute installation and executable basename')
        no_links(directory)
        targets[key] = (directory.resolve(), executable)
    backup_root = Path(config['backup_root'])
    if not backup_root.is_absolute():
        raise ValueError('Configuration requires an absolute backup root')
    no_links(backup_root)
    backup_root = backup_root.resolve()
    first, second = (targets[key][0] for key in ('test', 'release'))
    if first == second or first in second.parents or second in first.parents:
        raise ValueError('Test and release installations must be independent')
    if any(backup_root == target or target in backup_root.parents for target in (first, second)):
        raise ValueError('Program backups must remain outside the owner installations')
    return targets, backup_root


def program_file(name):
    relative = safe_relative(name)
    if name in SKIP:
        return False
    if len(relative.parts) == 1:
        return (name in ROOT_TEXT or name in BUNDLED_DATA or name == 'scummvm.exe' or
                relative.suffix.lower() in {'.dll', '.dat', '.zip'})
    return (relative.parts[0] in {'doc', 'LICENSES'} or
            relative.parts[:3] == ('engines', 'gooka', 'localization'))


def package_files(package):
    no_links(package)
    manifest_path = package / 'BUILD-MANIFEST.json'
    no_links(manifest_path)
    manifest = json.loads(manifest_path.read_text(encoding='utf-8-sig'))
    if not re.fullmatch('[0-9a-f]{40}', manifest.get('source_sha', '')):
        raise ValueError('Missing immutable source identity')
    files = manifest['files']
    if not isinstance(files, dict) or 'scummvm.exe' not in files:
        raise ValueError('Package has no executable manifest')
    if manifest.get('exe_sha256', files['scummvm.exe']) != files['scummvm.exe']:
        raise ValueError('Conflicting executable identity in manifest')
    folded = set()
    for name, expected in files.items():
        safe_relative(name)
        if name.lower() in folded:
            raise ValueError('Case-colliding package path: ' + name)
        folded.add(name.lower())
        source = package / name
        no_links(source)
        if not re.fullmatch('[0-9a-f]{64}', expected) or digest(source) != expected:
            raise ValueError('Package hash mismatch: ' + name)
        if name not in SKIP and not program_file(name):
            raise ValueError('Package contains non-program data: ' + name)
    verified = dict(files, **{'BUILD-MANIFEST.json': digest(manifest_path)})
    sums = package / 'SHA256SUMS.txt'
    if sums.exists():
        no_links(sums)
        verified['SHA256SUMS.txt'] = digest(sums)
    return manifest, verified


def verify_published_zip(package, archive, expected):
    if not re.fullmatch('[0-9a-f]{64}', expected or '') or digest(archive) != expected:
        raise ValueError('Published ZIP hash mismatch')
    with zipfile.ZipFile(archive) as zipped:
        entries = [entry for entry in zipped.infolist() if not entry.is_dir()]
        roots = {PurePosixPath(entry.filename).parts[0] for entry in entries}
        if len(roots) != 1:
            raise ValueError('Expected one official package root')
        names = set()
        for entry in entries:
            safe_relative(entry.filename)
            name = '/'.join(PurePosixPath(entry.filename).parts[1:])
            if not name or name in names:
                raise ValueError('Duplicate or invalid ZIP member')
            names.add(name)
            source = package / name
            no_links(source)
            if hashlib.sha256(zipped.read(entry)).hexdigest() != digest(source):
                raise ValueError('Extracted package differs from published ZIP: ' + name)
        actual = {p.relative_to(package).as_posix() for p in package.rglob('*') if p.is_file()}
        if actual != names:
            raise ValueError('Extracted package member set differs from official ZIP')


def plan(package, destination, exe_name, files):
    no_links(destination)
    if not destination.is_dir() or package == destination:
        raise ValueError('Existing independent owner installation required')
    operations = []
    for name, expected in sorted(files.items()):
        if name in SKIP:
            continue
        target = destination / (exe_name if name == 'scummvm.exe' else name)
        no_links(target)
        if target.exists() and not target.is_file():
            raise ValueError('Program destination is not a regular file: ' + str(target))
        operations.append((package / name, target, expected))
    return operations


def apply_plan(operations, backup):
    # Caller preflights every installation before the first write. Never delete
    # old files or personal state; retain overwritten program files for recovery.
    backup.mkdir(parents=True, exist_ok=False)
    (backup / 'PLAN.json').write_text(json.dumps(
        [{'source': str(source), 'target': str(target), 'sha256': expected,
          'backup': str(index) + '-' + target.name}
         for index, (source, target, expected) in enumerate(operations)], indent=2) + '\n')
    for index, (source, target, expected) in enumerate(operations):
        no_links(source)
        no_links(target)
        if digest(source) != expected:
            raise ValueError('Source changed after preflight: ' + str(source))
        if target.is_file() and digest(target) == expected:
            continue
        if target.is_file():
            shutil.copy2(target, backup / (str(index) + '-' + target.name))
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    for source, target, expected in operations:
        if digest(target) != expected:
            raise ValueError('Deployed runtime hash mismatch: ' + str(target))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path,
                        help='Private deployment JSON; defaults to CE_DEPLOY_CONFIG environment variable')
    parser.add_argument('--package', required=True, type=Path)
    parser.add_argument('--mode', choices=('test', 'official'), default='test')
    parser.add_argument('--published-zip', type=Path)
    parser.add_argument('--published-sha256')
    parser.add_argument('--apply', action='store_true', help='Write the preflighted deployment; otherwise plan only')
    args = parser.parse_args()
    config_path = args.config or os.environ.get('CE_DEPLOY_CONFIG')
    if not config_path:
        parser.error('Supply --config or CE_DEPLOY_CONFIG with private installation settings')
    targets, backup_base = load_config(Path(config_path))
    # Check original path before resolve(), which could hide a junction.
    no_links(args.package.absolute())
    package = args.package.resolve()
    manifest, files = package_files(package)
    if args.mode == 'official':
        if not args.published_zip or not args.published_sha256:
            parser.error('Official mode requires the downloaded published ZIP and its verified SHA256')
        verify_published_zip(package, args.published_zip, args.published_sha256)
        release = json.loads((package / 'CE-RELEASE.json').read_text(encoding='utf-8-sig'))
        if (release['version'] != manifest.get('ce_version') or
                (package / 'SOURCE-COMMIT.txt').read_text().strip() != manifest['source_sha']):
            raise ValueError('Official package version/source metadata conflict')
    selected = ('test',) if args.mode == 'test' else ('test', 'release')
    plans = {key: plan(package, *targets[key], files) for key in selected}
    receipt = {'mode': args.mode, 'source_sha': manifest['source_sha'],
               'ce_version': manifest.get('ce_version'),
               'executable_sha256': files['scummvm.exe'], 'applied': args.apply,
               'published_zip_sha256': args.published_sha256,
               'targets': {key: [{'path': str(target), 'sha256': sha}
                                 for source, target, sha in operations]
                           for key, operations in plans.items()}}
    if args.apply:
        stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
        backup_root = backup_base / stamp
        no_links(backup_root)
        for key, operations in plans.items():
            apply_plan(operations, backup_root / key)
        (backup_root / 'DEPLOYMENT.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps(receipt, indent=2))


if __name__ == '__main__':
    main()
