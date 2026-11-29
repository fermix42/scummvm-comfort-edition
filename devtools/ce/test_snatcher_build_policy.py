#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify generated production projects keep the STL policy source-local."""
import argparse
from pathlib import Path, PureWindowsPath
import xml.etree.ElementTree as ET

NS = {'m': 'http://schemas.microsoft.com/developer/msbuild/2003'}


def verify_project(path):
    tree = ET.parse(path)
    items = tree.findall('.//m:ClCompile', NS)
    owned = [x for x in items if 'Include' in x.attrib and
             PureWindowsPath(x.attrib['Include']).suffix == '.cpp' and
             PureWindowsPath(x.attrib['Include']).parent.name == 'snatcher']
    assert owned, f'{path}: no production Snatcher sources'
    updates = [x for x in items if 'Update' in x.attrib]
    policies = [x for x in updates if '_HAS_EXCEPTIONS' in ''.join(x.itertext())]
    assert len(policies) == 1, f'{path}: expected one source-local STL policy'
    policy = policies[0]
    glob = PureWindowsPath(policy.attrib['Update'])
    assert glob.name == '*.cpp' and glob.parent.name == 'snatcher', path
    assert glob.parent.parent.name == 'engines', path
    assert policy.find('m:PreprocessorDefinitions', NS).text == '_HAS_EXCEPTIONS=0;%(PreprocessorDefinitions)', path
    for node in tree.findall('.//m:DisableSpecificWarnings', NS):
        assert '4530' not in (node.text or '').split(';'), 'Do not suppress C4530'
    return len(owned)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-dir', type=Path, required=True)
    args = parser.parse_args()
    for name in ('snatcher', 'scummvm-detection'):
        count = verify_project(args.project_dir / (name + '.vcxproj'))
        print(f'{name}: verified source-local STL policy for {count} sources')


if __name__ == '__main__':
    main()
