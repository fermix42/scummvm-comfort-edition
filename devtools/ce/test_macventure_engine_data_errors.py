#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise actionable Amiga engine-data startup failures through native CLI."""
import argparse
import json
import os
from pathlib import Path
import shutil
import zipfile
from test_cli_client import Client


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('package', 'data', 'root'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    assert not args.root.exists(), 'Use a fresh disposable root'
    with zipfile.ZipFile(args.package / 'macventure.dat') as archive:
        members = {name: archive.read(name) for name in archive.namelist()}
    results = []
    for case in ('missing', 'unreadable', 'macintosh-only', 'version', 'font-missing',
                 'font-truncated', 'font-altered', 'pointer-missing', 'pointer-malformed'):
        runtime = args.root / case / 'runtime'
        runtime.mkdir(parents=True)
        # Fixture-only hard links are read-only inputs; the mutated bundle is
        # always a separately created file, never linked to the valid package.
        for source in args.package.iterdir():
            if source.is_file() and source.suffix.lower() in ('.exe', '.dll', '.dat', '.zip') and source.name != 'macventure.dat':
                try:
                    os.link(source, runtime / source.name)
                except OSError:
                    shutil.copyfile(source, runtime / source.name)
        bundle = runtime / 'macventure.dat'
        if case == 'unreadable':
            bundle.write_bytes(b'not a ZIP archive')
        elif case != 'missing':
            payloads = members.copy()
            if case == 'macintosh-only':
                payloads = {name: data for name, data in payloads.items() if not name.startswith('amiga/')}
            elif case.endswith('-missing'):
                del payloads['amiga/classic-topaz8.font' if case.startswith('font') else 'amiga/normal-pointer.mvcp']
            elif case == 'version':
                payloads['amiga/version'] = b'0\n'
            elif case == 'font-truncated':
                payloads['amiga/classic-topaz8.font'] = payloads['amiga/classic-topaz8.font'][:-1]
            elif case == 'font-altered':
                data = payloads['amiga/classic-topaz8.font']
                payloads['amiga/classic-topaz8.font'] = data[:100] + bytes([data[100] ^ 1]) + data[101:]
            elif case == 'pointer-malformed':
                payloads['amiga/normal-pointer.mvcp'] = b'bad!' + payloads['amiga/normal-pointer.mvcp'][4:]
            with zipfile.ZipFile(bundle, 'w') as archive:
                for name, data in payloads.items():
                    archive.writestr(name, data)
        client = Client(runtime / 'scummvm.exe', args.root / case / 'native', runtime, offscreen=True)
        try:
            result = client.command('launch', path=str(args.data), platform='amiga', game='deja_vu',
                                    engine='macventure', check=False, timeout=30)
            if case == 'missing' and result.get('ok'):
                # Normal Windows builds retain the same built-in engine-data
                # archive fallback used by Macintosh. A valid fallback is safe.
                state = client.command('wait', field='adapter.available', equals=True, timeout_ms=15000)
                assert state['adapter']['available']
                client.close()
                client = None
                results.append(dict(case=case, validated_builtin_archive_fallback=True, exit_code=0))
                print(case, 'PASS (standard Windows bundle fallback)', flush=True)
                continue
            if result.get('ok'):
                result = client.receive(timeout=30)
            assert not result['ok'] and result['error'] == 'engine_start_failed', result
            assert 'macventure.dat' in result['message'], result
            assert ('supplied with this CE build' in result['message']), result
            code = client.process.wait(timeout=15)
            assert code == 2, code
            client.close(expected=2)
            client = None
            # All archive/stream ownership must be released after failure.
            if bundle.exists():
                bundle.rename(runtime / 'retained-invalid-bundle.dat')
            results.append(dict(case=case, message=result['message'], exit_code=code))
            print(case, 'PASS', flush=True)
        finally:
            if client is not None:
                client.abort()
    (args.root / 'result.json').write_text(json.dumps(dict(status='PASS', cases=results), indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
