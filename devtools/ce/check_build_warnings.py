#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Classify MSVC build diagnostics against individually reviewed source contexts."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
REGISTRY = Path('doc/ce-development/COMPILER-WARNINGS.json')
WARNING = re.compile(r'\bwarning\s+([A-Za-z]+\d+)\s*:\s*(.*)', re.IGNORECASE)
LOCATION = re.compile(r'^(.*)\((\d+)(?:,(\d+))?\)\s*:\s*$')
PROJECT = re.compile(r'\s+\[[^\]]+\.(?:vcxproj|proj|sln)\]\s*$')


def read_log(path):
    data = path.read_bytes()
    return data.decode('utf-16' if data.startswith((b'\xff\xfe', b'\xfe\xff')) else 'utf-8-sig', errors='replace')


def parse_diagnostics(text):
    """Deduplicate MSBuild's repeated summaries, retaining emission counts.

    Unknown warning formats fail closed instead of disappearing from the report.
    Absolute source prefixes (including subst drives) and project suffixes are
    build-local; the repository source suffix is checked during classification.
    """
    found = {}
    for raw in text.splitlines():
        line = re.sub(r'^\s*\d+>', '', raw.strip())
        match = WARNING.search(line)
        if not match:
            if re.search(r'(?:^|:\s*)warning\b(?!\(s\))', line, re.IGNORECASE):
                key = ('', None, None, 'unparsed', line)
            else:
                continue
        else:
            location = LOCATION.match(line[:match.start()].strip())
            source, row, column = ('', None, None)
            if location:
                source = location[1].replace('\\', '/').strip()
                row = int(location[2])
                column = int(location[3]) if location[3] else None
            message = PROJECT.sub('', match[2]).strip()
            key = (source, row, column, match[1].upper(), message)
        if key in found:
            found[key]['emissions'] += 1
        else:
            found[key] = dict(zip(('source', 'line', 'column', 'code', 'message'), key), emissions=1)
    return list(found.values())


def review_validity(root, registry):
    """Acceptance is invalidated by pin, implementation, type or caller drift."""
    invalid = {}
    for name, vendor in registry['vendors'].items():
        reasons = []
        try:
            pin = json.loads((root / vendor['revision_file']).read_text(encoding='utf-8'))
            if pin[vendor['revision_key']] != vendor['revision']:
                reasons.append('vendor revision changed')
            for path, expected in vendor['sources_sha256_lf'].items():
                data = (root / path).read_bytes().replace(b'\r\n', b'\n')
                if hashlib.sha256(data).hexdigest() != expected:
                    reasons.append('reviewed source context changed: ' + path)
        except (OSError, KeyError, ValueError) as error:
            reasons.append('review context unavailable: ' + str(error))
        if reasons:
            invalid[name] = reasons
    return invalid


def classify(text, root, registry, profile):
    invalid = review_validity(root, registry)
    accepted, unreviewed, observed = [], [], set()
    for diagnostic in parse_diagnostics(text):
        candidates = []
        for entry in registry['diagnostics']:
            source = diagnostic['source'].lower()
            expected = entry['source'].lower()
            if source == expected or source.endswith('/' + expected):
                candidates.append(entry)
        accepted_entry = None
        for entry in candidates:
            if (profile in entry['profiles']
                    and diagnostic['code'] == entry['code']
                    and diagnostic['message'] == entry['message']
                    and diagnostic['line'] == entry['line']):
                observed.add(entry['id'])
                if entry['vendor'] in invalid:
                    continue
                source_line = (root / entry['source']).read_text(encoding='utf-8').splitlines()[entry['line'] - 1].strip()
                if source_line == entry['expression']:
                    accepted_entry = entry
                    break
        if accepted_entry:
            accepted.append(dict(diagnostic, source=accepted_entry['source'], review=accepted_entry['id']))
        else:
            unreviewed.append(dict(diagnostic, reason='No current acceptance for this source, code, message, location and profile'))
    # Absence is informational: incremental/partial builds may not compile a TU.
    absent = [entry['id'] for entry in registry['diagnostics']
              if profile in entry['profiles'] and entry['id'] not in observed]
    return dict(status='FAIL' if unreviewed else 'PASS', profile=profile,
                accepted=accepted, unreviewed=unreviewed, not_observed=absent,
                invalidated_vendors=invalid)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--log', type=Path, required=True)
    parser.add_argument('--profile', required=True,
                        help='Actual build configuration, e.g. windows-msvc-x64-release')
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--registry', type=Path, default=REGISTRY)
    parser.add_argument('--output', type=Path, required=True,
                        help='Private/local JSON verification report; may contain build paths')
    args = parser.parse_args()
    root = args.root.resolve()
    registry_path = args.registry if args.registry.is_absolute() else root / args.registry
    registry = json.loads(registry_path.read_text(encoding='utf-8'))
    result = classify(read_log(args.log), root, registry, args.profile)
    args.output.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(f"Compiler warnings: {len(result['accepted'])} reviewed, {len(result['unreviewed'])} unreviewed")
    for diagnostic in result['unreviewed']:
        print(f"UNREVIEWED {diagnostic['source']}:{diagnostic['line']} {diagnostic['code']}: {diagnostic['message']}")
    for name, reasons in result['invalidated_vendors'].items():
        print(f"INVALIDATED {name}: {'; '.join(reasons)}")
    if result['not_observed']:
        print('NOT OBSERVED (possibly resolved or not compiled): ' + ', '.join(result['not_observed']))
    return 1 if result['unreviewed'] else 0


if __name__ == '__main__':
    raise SystemExit(main())
