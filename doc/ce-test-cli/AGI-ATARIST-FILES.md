# King's Quest II Atari ST VERSION 1.0 files

For the reconstructed early Atari ST release, the game directory needs exactly
these two extracted raw disk images:

| Required filename | Size |
|---|---:|
| `kq2st1.img` | 368,640 bytes |
| `kq2st2.img` | 368,640 bytes |

Keep both in the same directory and add that directory to ScummVM CE. Detection
matches both fixed filenames and their audited content. The images contain the
game's pictures, views, logic, sounds, dictionary and inventory data; loose DOS AGI
resources are unnecessary. Use the existing extracted images or the checked-in
`devtools/ce/extract_kq2_atarist.py` conversion workflow. Renaming a protected STX
image to `.img` does not convert it to this raw format.

The game does not need a separate original `KQ.PRG`/`interpreter.prg`, TOS ROM,
STX source archive or `extraction.json` to play. Preserve source material as
archives if desired; it is not runtime input.

For original Atari ST glyphs, optionally place `agi-font-atarist.bin` in the game
directory. It is a 2,048-byte raw 256-character 8x8 bitmap. The loader also accepts
the alternative GEM font file `agi-font-atarist-system.fnt`. Without a supplied
font, the compiled PC-BIOS fallback is used and the game remains playable.
These proprietary font assets are not included in the source repository.

The owner completed the game,confirmed the swimming correction,and explicitly
authorized removal of the unstable designation. Only the pinned early KQ2 ST1.0
detection entry is promoted; this does not broaden support to other ST revisions
or authorize release publication.
