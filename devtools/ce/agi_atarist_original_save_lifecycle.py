#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Original protected-game save/restore and subsequent authored room replay.

Uses read-only private game copies and a generated disposable native save image.
Initialization/formatting is excluded: original save-slot headers are supplied,
with unused byte13 nonzero for Hatari's image-persistence validity check.
No original interpreter routine, resource, save payload or RAM value is replaced.
Pass the same arguments as agi_atarist_original_restart.py, with --skip-intro.
"""
import hashlib
import shutil
import stat
from pathlib import Path
from agi_atarist_original_restart import main


def setup(args, client):
    copies = []
    for index, source in enumerate((args.disk_a, args.disk_b)):
        target = client.root / f'game-{index+1}.stx'
        shutil.copyfile(source, target)
        target.chmod(stat.S_IREAD)
        copies.append(target)
    # Original3246 writes header magic123403;52 single-sided nine-sector
    # tracks hold26 slots. Unused padding is deterministic in this fixture.
    blank = bytearray(368640)
    for slot in range(26):
        offset = slot * 2 * 9 * 512
        blank[offset:offset+3] = bytes.fromhex('123403')
    blank[13] = 2  # Hatari Floppy_IsBootSectorOK; not original save metadata.
    save = client.root / 'save-disk.st'
    if args.save_image:
        source = args.save_image.read_bytes()
        assert len(source) == len(blank) and source[:3] == bytes.fromhex('123403')
        save.write_bytes(source)
        save.chmod(stat.S_IREAD)
    else:
        save.write_bytes(blank)
    client.command('disk a ' + str(copies[0]))
    client.command('hatari-option --protect-floppy auto')
    client.command('pause')  # Applying emulator options resumes its CPU.
    return copies


def capture(args, client, report, snapshot, disks):
    save_disk = client.root / 'save-disk.st'
    before_disk = hashlib.sha256(save_disk.read_bytes()).hexdigest()

    def step(frames):
        client.step(frames)
        disks()

    def ready(room):
        for _ in range(400):
            step(6)
            current = snapshot()
            drawn = current['registration']['objects'] and current['registration']['objects'][0]['flags'] & 1
            if current['room'] == room and drawn and not current['variables'][13]:
                return current
        raise AssertionError(('Original room readiness', room, current))

    def move_to_forest():
        client.key(77)
        ready(2)
        client.key(77)
        step(60)
        current = snapshot()
        assert current['room'] == 2 and current['ego']['direction'] == 0, current
        assert current['ego_history']['previous_x'] == current['ego']['x'], current
        assert current['ego_history']['previous_y'] == current['ego']['y'], current
        return current

    step(120)
    before = snapshot()
    assert before['ego'] == dict(x=100, y=100, direction=0), before
    if args.moving_save:
        assert not args.save_image, 'Moving-save creation and cold replay are separate invocations'
        client.key(77)
        step(6)
    if not args.save_image:
        client.key(61)  # Original F3 save; CE intentionally retains F5.
        step(120)
        if args.moving_save:
            before = snapshot()  # Save UI freezes this actual moving object record.
            assert before['ego']['direction'] == 3 and before['ego']['y'] == 100, before
        client.type_text('a\n')
        step(120)
        client.command('disk a ' + str(save_disk))
        client.step(30)
        client.key(28)
        step(600)
        step(120)
        log = (client.root / 'stderr.log').read_text(errors='replace')
        assert 'The game has been saved.' in log and 'Updated the contents of floppy image' in log, log[-1500:]
    saved_hash = hashlib.sha256(save_disk.read_bytes()).hexdigest()
    assert args.save_image or saved_hash != before_disk, 'No persistent original save was written'
    if args.moving_save:
        client.key(77)
        step(60)
    diverged = move_to_forest()
    client.key(63)  # Original F5 restore; CE intentionally retains F7.
    step(120)
    client.type_text('a\n')
    step(120)
    client.command('disk a ' + str(save_disk))
    client.step(30)
    client.key(28)
    # Resource loading can require several game-disk prompts after payload read.
    for _ in range(30):
        step(120)
        restored = snapshot()
        pose_matches = restored['ego'] == before['ego'] if not args.moving_save else (
            restored['ego']['y'] == before['ego']['y'] and restored['ego']['direction'] == 3)
        if (restored['room'] == 1 and pose_matches and
                restored['loaded_views'] == before['loaded_views'] and
                restored['active_logics'] == before['active_logics']):
            break
    else:
        raise AssertionError(('Original restore did not settle', restored))
    step(120)
    restored = snapshot()
    if args.moving_save:
        # Finish the original restore/disk acknowledgement before observing
        # resumed motion. At the normal prompt this is an empty command.
        client.key(28)
        for _ in range(40):
            step(60)
            restored = snapshot()
            if restored['ego']['x'] > before['ego']['x']:
                break
        client.screenshot('moving-restore-settled')
    fields = ('room', 'loaded_views', 'active_logics') if args.moving_save else ('room', 'ego', 'ego_history', 'loaded_views', 'active_logics')
    for field in fields:
        assert restored[field] == before[field], (field, before[field], restored[field])
    assert restored['registration']['active_count'] == before['registration']['active_count']
    assert restored['registration']['slots'] == before['registration']['slots']
    assert hashlib.sha256(save_disk.read_bytes()).hexdigest() == saved_hash
    if args.moving_save:
        assert restored['ego']['x'] > before['ego']['x'], (before, restored)
        assert restored['ego_history']['previous_x'] == restored['ego']['x'] - 1, restored
        assert restored['ego_history']['previous_y'] == restored['ego']['y'], restored
        assert restored['direction_latches'] == before['direction_latches'] == dict(input=3,key=3)
        client.key(77)
        step(60)
    stopped = snapshot()
    assert stopped['ego_history']['previous_x'] == stopped['ego']['x'] and stopped['ego']['direction'] == 0
    continued = move_to_forest()
    for field in ('room', 'loaded_views', 'active_logics'):
        assert continued[field] == diverged[field]
    report.update(result='PASS', before_save=before, diverged=diverged, restored=restored,
                  continued=continued, save_disk_sha256=saved_hash,
                  save_disk_unchanged_by_restore=True, cold_original_restore=bool(args.save_image),
                  moving_save=args.moving_save, restored_stopped=stopped,
                  limitations=['Generated native slot headers; original disk initialization/formatting excluded',
                               'Unused image header byte13=2 permits Hatari host persistence; not original metadata',
                               'Actual original save/restore UI, serializer, disk I/O, resource rebuilding and authored scripts execute',
                               'Selected normal-motion or stopped-ego save; other room histories remain separate',
                               'Asynchronous timing excludes forest x/time/animation phase'])
    for index, source in enumerate((args.disk_a, args.disk_b)):
        assert hashlib.sha256((client.root / f'game-{index+1}.stx').read_bytes()).digest() == hashlib.sha256(source.read_bytes()).digest()
    if args.save_image:
        assert hashlib.sha256(args.save_image.read_bytes()).hexdigest() == saved_hash


if __name__ == '__main__':
    main(session_setup=setup, lifecycle=capture)
