#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inventory CE C/C++ deltas against the upstream release (source only)."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess

from check_standards import CPP, ROOT, git, source_errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', default='v2026.4.0')
    parser.add_argument('--clang-format', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    names = git('diff', '--name-only', '--diff-filter=ACMR', args.baseline, 'HEAD').splitlines()

    def inspect(name):
        path = Path(name)
        if path.suffix not in CPP:
            return None
        # Vendored libraries retain their own formatting and attribution.
        vendor = any(part in {'libchdr', 'nuked_opn2', 'gens_ym2612', 'contrib'} for part in path.parts)
        old = subprocess.run(['git', 'show', f'{args.baseline}:{name}'], cwd=ROOT,
                             capture_output=True, encoding='utf-8')
        after = git('show', f'HEAD:{name}')
        group = ('Snatcher' if name.startswith('engines/snatcher/') else
                 'Nox' if name.startswith('engines/nox/') else
                 'SCI' if name.startswith('engines/sci/') else
                 'Infrastructure' if path.parts[0] in {'common', 'backends', 'base', 'gui'} else
                 'Other')
        findings = [] if vendor else source_errors(path, old.stdout if not old.returncode else '', after, args.clang_format)
        return {'path': name, 'group': group, 'new': bool(old.returncode),
                'vendor_review': vendor, 'findings': findings}

    with ThreadPoolExecutor(max_workers=4) as pool:
        records = [row for row in pool.map(inspect, names) if row]
    result = {'baseline': git('rev-parse', args.baseline + '^{commit}').strip(),
              'head': git('rev-parse', 'HEAD').strip(), 'files': records}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    for group in ('Snatcher', 'Nox', 'Infrastructure', 'SCI', 'Other'):
        rows = [row for row in records if row['group'] == group]
        print(f'{group}: {len(rows)} files, {sum(bool(row["findings"]) for row in rows)} with automated findings')


if __name__ == '__main__':
    main()
