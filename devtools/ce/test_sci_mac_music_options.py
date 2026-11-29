#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check native Macintosh SCI device registration and saved preference precedence."""
import argparse
import configparser
import hashlib
import json
from pathlib import Path
import subprocess
import time

from test_cli_client import Client


TYPES = {'adlib': 5, 'mac_sci_authentic': 13, 'mac_sci_enhanced': 14,
         'mac_sci_enhanced_stereo': 15}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', required=True, type=Path)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--sci0-data', required=True, type=Path)
    parser.add_argument('--sci1-data', required=True, type=Path)
    args = parser.parse_args()
    args.exe = args.exe.resolve(strict=True)
    args.root = args.root.resolve()
    args.root.mkdir(parents=True, exist_ok=False)
    extra = Path(__file__).resolve().parents[2] / 'dists/engine-data'
    catalog = subprocess.run([str(args.exe), '--list-audio-devices'],
                             capture_output=True, text=True, check=True, timeout=30)
    for device, label in [('mac_sci_authentic', 'Macintosh (Authentic)'),
                          ('mac_sci_enhanced', 'Macintosh (Enhanced)'),
                          ('mac_sci_enhanced_stereo', 'Macintosh (Enhanced Stereo)'),
                          ('mt32', 'MT-32')]:
        assert device in catalog.stdout and label in catalog.stdout, catalog.stdout
    (args.root / 'devices.txt').write_text(catalog.stdout, encoding='utf-8')
    results = []
    for game, data, default in [('hoyle1', args.sci0_data.resolve(strict=True), 14),
                                ('castlebrain', args.sci1_data.resolve(strict=True), 15)]:
        cases = [(None, None, None, default), ('auto', None, None, default),
                 ('adlib', None, None, 5),
                 ('mac_sci_authentic', 'auto', None, default),
                 ('mac_sci_authentic', 'adlib', None, 5),
                 ('mac_sci_authentic', None, 'mac_sci_enhanced', 14)]
        cases += [(device, None, None, value) for device, value in TYPES.items()
                  if device != 'adlib']
        cases += [('adlib', device, None, value) for device, value in TYPES.items()
                  if device != 'adlib']
        for index, (global_device, game_device, override, expected) in enumerate(cases):
            root = args.root / f'{game}-{index:02d}'
            config = configparser.ConfigParser(interpolation=None)
            config['scummvm'] = {'enable_unsupported_game_warning': 'false',
                                  'confirm_exit': 'false', 'console': 'false',
                                  'gui_return_to_launcher_at_exit': 'false',
                                  'autosave_period': '0', 'ce_achievements_popups_enabled': 'false'}
            config['cli-game'] = {'engineid': 'sci', 'gameid': game,
                                  'platform': 'macintosh', 'path': str(data),
                                  'check_gamedata': 'false'}
            if global_device is not None:
                config['scummvm']['music_driver'] = global_device
            if game_device is not None:
                config['cli-game']['music_driver'] = game_device
            for restart in range(2):
                client = Client(args.exe, root, extra)
                try:
                    if restart == 0:
                        with (root / 'profile.ini').open('w', encoding='utf-8') as stream:
                            config.write(stream)
                    client.launch(data, 'macintosh', game=game, engine='sci',
                                  music_driver=override if override and restart == 0 else 'configured')
                    time.sleep(0.5)
                    state = client.command('inspect')['adapter']
                    selected_type = TYPES[global_device] if override and restart else expected
                    assert state['music_type'] == selected_type and state['sound']['ok'], state
                    client.close()
                except BaseException:
                    client.abort()
                    raise
                saved = configparser.ConfigParser(interpolation=None)
                saved.read(root / 'profile.ini', encoding='utf-8')
                assert saved['scummvm'].get('music_driver') == global_device
                assert saved['cli-game'].get('music_driver') == game_device
                capabilities = saved['cli-game'].get('guioptions', '')
                for capability in ['sndMacSCI', 'midiAdLib', 'midiMt32', 'midiGM']:
                    assert capability in capabilities, capabilities
            results.append({'game': game, 'global': global_device, 'per_game': game_device,
                            'transient': override, 'selected_type': expected,
                            'cold_restart': True, 'saved_choices_preserved': True})
            print(json.dumps(results[-1]), flush=True)
    summary = {'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
               'registration': True, 'cases': results,
               'boundary': 'Native configuration and restart checks; no desktop GUI automation.'}
    (args.root / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
