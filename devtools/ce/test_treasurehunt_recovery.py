#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise production Treasure Hunt recovery with bounded native I/O faults.

Uses an owned copy of a real-game checkpoint. Opaque progress-file mutations are
controlled failure fixtures, not evidence of gameplay completion.
The disposable root must contain valid Disc 1 slot 1 and Autosave slot 0.
"""

import argparse
import gzip
import hashlib
import json
import struct
import zlib
from pathlib import Path

from test_cli_client import Client
from test_treasurehunt_saves import inventory


def contents(path):
    data = path.read_bytes()
    return gzip.decompress(data) if data.startswith(b'\x1f\x8b') else data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'extra', 'game_data', 'root'):
        parser.add_argument('--' + name.replace('_', '-'), required=True, type=Path)
    args = parser.parse_args()
    root = args.root.resolve(strict=True)
    assert (root / 'ce-test-cli.marker').read_text() == 'ce-test-cli/1\n'
    seed = contents(root / 'saves' / 'cli-game.s01')
    magic = seed[-16:-12]
    version, length, checksum = struct.unpack('<III', seed[-12:])
    assert magic == b'CETH' and version == 1 and zlib.crc32(seed[:-16]) == checksum
    old_bundle = seed[-16-length:-16]
    player_length = struct.unpack_from('<H', old_bundle, 2)[0]
    desired = [b'CE recovery fixture ' + bytes([i]) for i in range(5)]
    body = old_bundle[:4+player_length] + b''.join(
        b'\x01' + struct.pack('<I', len(data)) + data for data in desired)
    data = seed[:-16-length] + body
    snapshot = root / 'saves' / 'cli-game.s90'
    snapshot.write_bytes(gzip.compress(data + b'CETH' + struct.pack('<III', 1, len(body), zlib.crc32(data))))
    client = Client(args.exe, root, args.extra, startup_slot=90)
    try:
        client.launch(args.game_data, 'windows', game='bluestreasurehunt', engine='scumm')
        state = client.command('wait', field='adapter.can_save', equals=True, timeout_ms=10000)
        player = state['adapter']['player']
        room, owner = state['adapter']['room'], state['session']
        paths = [root / 'saves' / f'cli-game-{player}.{suffix}'
                 for suffix in ('bca', 'tha', 'thb', 'thc', 'thd')]
        # Never let synthetic native bytes run through original game scripts.
        # They are restored/rolled back only while the VM remains at this checkpoint.
        original = {path: path.read_bytes() if path.exists() else None for path in paths}
        assert [contents(path) for path in paths] == desired
        client.command('save', slot=90, description='Controlled native progress fixture')
        snapshot_hash = hashlib.sha256(snapshot.read_bytes()).hexdigest()
        client.command('input', kind='logical', action='treasure_io_fault', phase='snapshot')
        result = client.command('save', slot=90, description='Must not replace checkpoint', check=False)
        assert not result['ok'], result
        assert hashlib.sha256(snapshot.read_bytes()).hexdigest() == snapshot_hash
        assert not list((root / 'saves').glob('*.ce-stage'))
        assert not list((root / 'saves').glob('*.ce-previous'))
        autosave = root / 'saves' / 'cli-game.s00'
        saved_autosave = autosave.read_bytes()
        client.command('input', kind='logical', action='treasure_io_fault', phase='snapshot')
        result = client.command('input', kind='logical', action='save_policy_probe',
                                operation='automatic', slot=0, check=False)
        assert not result['ok']
        assert autosave.read_bytes() == saved_autosave
        before = [b'Displaced native progress ' + bytes([i]) for i in range(5)]
        for path, data in zip(paths, before):
            path.write_bytes(data)
        client.command('input', kind='logical', action='treasure_io_fault', phase='progress', after=2)
        client.command('load', slot=90)
        state = client.command('wait', field='scummvm_dialog', equals=True, timeout_ms=10000)
        assert state['adapter']['last_load_failed'], state['adapter']
        assert state['adapter']['room'] == room and state['session'] == owner
        assert [contents(path) for path in paths] == before
        assert state['adapter']['test_faults_consumed'] == 3
        # Dismiss the ordinary load-error dialog through native keyboard events.
        for phase in ('down', 'up'):
            client.command('input', kind='key', key=13, ascii=13, phase=phase)
        client.command('wait', field='scummvm_dialog', equals=False, timeout_ms=10000)
        client.command('load', slot=90)
        state = client.command('advance', frames=3)
        assert not state['adapter']['last_load_failed']
        assert [contents(path) for path in paths] == desired
        assert state['adapter']['room'] == room and state['session'] == owner
        # Invalid snapshot data must fail before touching native progress or VM.
        bad = root / 'saves' / 'cli-game.s91'
        bad.write_bytes(snapshot.read_bytes()[:80])
        files = inventory(root)
        assert not client.command('load', slot=91, check=False)['ok']
        assert inventory(root) == files
        assert client.command('inspect')['adapter']['room'] == room
        # Recover genuine data before allowing the interpreter to run again.
        for path, data in original.items():
            if data is None:
                path.unlink(missing_ok=True)
            else:
                path.write_bytes(data)
        client.command('load', slot=1)
        client.command('advance', frames=3)
        client.close()
        client = None
        report = dict(exe_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                      snapshot_publish_rollback=True, partial_progress_rollback=True,
                      automatic_publish_rollback=True,
                      populated_bundle_round_trip=True, invalid_snapshot_preservation=True,
                      controlled_failure_fixture=True, complete_playthrough=False)
        (root.parent / (root.name + '-recovery-result.json')).write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps(report, indent=2))
    finally:
        if client is not None:
            client.abort()


if __name__ == '__main__':
    main()
