#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check CE changes without rewriting inherited code or the working tree."""

import argparse
import difflib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
CPP = {'.cpp', '.h', '.cc', '.c', '.hpp'}
# These upstream files inherit the repository GPL without a per-file notice.
# Keep the exception exact; an existing explicit notice may never be removed.
INHERITED_LICENSE = {'test/audio/rate.h', 'test/system/null_osystem.cpp',
                     'test/system/null_osystem.h'}


def has_license(text):
    header = text[:3000]
    return ('SPDX-License-Identifier: GPL-3.0-or-later' in header or
            ('GNU General Public License' in header and 'any later version' in header))


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT).decode('utf-8')


def message_errors(message):
    lines = message.strip().splitlines()
    errors = []
    prefixes = {'COMMON', 'GUI', 'BACKENDS', 'BASE', 'GRAPHICS', 'AUDIO',
                'VIDEO', 'IMAGE', 'MATH', 'DOC', 'DEVTOOLS', 'BUILD', 'CI',
                'DISTS', 'TEST', 'ALL', 'ENGINES', 'CONFIGURE', 'WIN32',
                'ANDROID', 'IOS', 'MACOSX', 'RELEASE', 'SDL'}
    prefixes.update(p.parent.name.upper() for p in (ROOT / 'engines').glob('*/configure.engine'))
    if not lines:
        return ['Empty commit message']
    match = re.match(r'^([A-Z][A-Z0-9_]*): (\S.*)$', lines[0])
    if not match or match[1] not in prefixes:
        errors.append('Use an established uppercase subsystem prefix')
    if len(lines[0]) > 50:
        errors.append('Commit subject exceeds 50 characters')
    if len(lines) > 1 and lines[1]:
        errors.append('Separate body from subject with a blank line')
    for line in lines[2:]:
        if len(line) > 72 and not re.match(r'\S+://|\S+-by:', line, re.I):
            errors.append('Wrap commit prose near 72 characters')
    return errors


def changed_ranges(before, after):
    if not before:
        return [(1, len(after.splitlines()))] if after else []
    return [(j1 + 1, j2) for tag, i1, i2, j1, j2 in
            difflib.SequenceMatcher(None, before.splitlines(), after.splitlines(),
                                   autojunk=True).get_opcodes()
            if tag != 'equal' and j2 > j1]


def formatter_errors(formatter):
    try:
        result = subprocess.run([formatter, '--version'], capture_output=True,
                                text=True, check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        return [f'Cannot execute clang-format: {error}']
    if not re.search(r'\bclang-format version 18\.1\.8\b', result.stdout):
        return ['clang-format 18.1.8 is required for changed C/C++ files']
    return []


def source_errors(path, before, after, formatter):
    errors = []
    ranges = changed_ranges(before, after)
    lines = after.splitlines()
    if path.suffix not in CPP or not ranges:
        return errors
    header = after[:3000]
    inherited_license = (path.as_posix() in INHERITED_LICENSE and before and
                         not has_license(before))
    if not has_license(after) and not inherited_license:
        errors.append('Review missing GPLv3+ license header')
    if path.suffix in {'.h', '.hpp'} and not before:
        guard = re.search(r'^#ifndef ([A-Z][A-Z0-9_]*_H)\s*\n#define \1\b', after, re.M)
        test_suite = (path.parts[0] == 'test' and '#include <cxxtest/TestSuite.h>' in header and
                      re.search(r':\s*public\s+CxxTest::TestSuite\b', after))
        if not guard and not test_suite:
            errors.append('New header needs a unique uppercase subsystem/file guard')
    # A small, unambiguous subset; architectural portability still needs review.
    hazard = re.compile(r'^\s*#\s*include\s*[<"](?i:windows\.h)[>"]|\b(?:fopen|CreateFileA|CreateFileW|strdup)\b')
    for first, last in ranges:
        for index in range(first - 1, last):
            if hazard.search(lines[index]) and path.parts[0] == 'engines':
                errors.append(f'{index + 1}: use project portability abstractions')
    if formatter:
        command = [formatter, '--style=file', '--sort-includes=false', '--output-replacements-xml',
                   '--assume-filename=' + str(ROOT / path)]
        command.extend(f'--lines={first}:{last}' for first, last in ranges)
        result = subprocess.run(command, input=after, text=True, encoding='utf-8', capture_output=True,
                                cwd=ROOT, check=True)
        replacements = ET.fromstring(result.stdout)
        if replacements.get('incomplete_format') == 'true':
            errors.append('Formatter could not parse the changed code completely')
        if replacements.findall('replacement'):
            errors.append('Changed ranges differ from .clang-format')
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--staged', action='store_true')
    group.add_argument('--base', help='Compare committed HEAD against this ref')
    parser.add_argument('--message-file', type=Path)
    parser.add_argument('--commits', help='Check messages in this revision range')
    parser.add_argument('--clang-format', default=os.environ.get('CLANG_FORMAT'))
    args = parser.parse_args()
    errors = []
    if args.message_file:
        errors.extend(message_errors(args.message_file.read_text(encoding='utf-8')))
    if args.commits:
        for revision in git('rev-list', '--no-merges', args.commits).splitlines():
            errors.extend(f'{revision[:12]}: {e}' for e in
                          message_errors(git('show', '-s', '--format=%B', revision)))
    if args.staged or args.base:
        diff_args = ['--cached'] if args.staged else [args.base, 'HEAD']
        check = subprocess.run(['git', 'diff', '--check', *diff_args], cwd=ROOT,
                               text=True, capture_output=True)
        if check.returncode:
            errors.append(check.stdout + check.stderr)
        names = git('diff', '--name-only', '-z', '--diff-filter=ACMR', *diff_args).split('\0')
        formatter = args.clang_format or shutil.which('clang-format-18') or shutil.which('clang-format')
        formatter_checked = False
        for name in filter(None, names):
            path = Path(name)
            if path.suffix not in CPP:
                continue
            if not formatter:
                errors.append('clang-format 18.1.8 is required for changed C/C++ files')
                break
            if not formatter_checked:
                version_errors = formatter_errors(formatter)
                if version_errors:
                    errors.extend(version_errors)
                    break
                formatter_checked = True
            old_ref = 'HEAD' if args.staged else args.base
            old = subprocess.run(['git', 'show', f'{old_ref}:{name}'], cwd=ROOT,
                                 capture_output=True, text=True, encoding='utf-8')
            after = git('show', f':{name}' if args.staged else f'HEAD:{name}')
            errors.extend(f'{name}: {e}' for e in
                          source_errors(path, old.stdout if old.returncode == 0 else '', after, formatter))
    if not any((args.staged, args.base, args.message_file, args.commits)):
        parser.error('Select --staged, --base, --message-file or --commits')
    for error in errors:
        print(error, file=sys.stderr)
    print(f'CE standards: {len(errors)} error(s)')
    return bool(errors)


if __name__ == '__main__':
    sys.exit(main())
