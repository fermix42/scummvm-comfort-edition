# King's Quest II Atari ST VERSION 1.0 files

For the supported early Atari ST release, use either the original STX pair or
the previously supported extracted raw IMG pair. Keep the two files of the
chosen pair in the same directory and add that directory to ScummVM CE.

## Original STX files — no conversion needed

| Required filename | Size |
|---|---:|
| `King's_Quest_II_-_Romancing_the_Throne_(A).stx` | 365,328 bytes |
| `King's_Quest_II_-_Romancing_the_Throne_(B).stx` | 365,328 bytes |

Keep these original filenames. Detection fingerprints both file contents and
sizes; a `.stx` extension alone does not enable another release. The matched
sector-only Pasti v3 files are decoded once into read-only memory. No `.img`
files or extraction directory are created. Extra unmatched images in the folder
cannot replace the pair selected by detection. General fuzzy/protection STX
layouts and unsupported interpreter versions are outside this support.

## Extracted raw images — still supported

| Required filename | Size |
|---|---:|
| `kq2st1.img` | 368,640 bytes |
| `kq2st2.img` | 368,640 bytes |

Detection matches both fixed filenames and their audited content. The images contain the
game's pictures, views, logic, sounds, dictionary and inventory data; loose DOS AGI
resources are unnecessary. Existing extracted installations and saves remain
compatible. The old `devtools/ce/extract_kq2_atarist.py` workflow remains available
for archival work, but is no longer required for the supported original pair.
Renaming a STX file to `.img` does not convert it to raw format.

The game does not need a separate original `KQ.PRG`/`interpreter.prg`, TOS ROM,
ZIP archive or `extraction.json` to play. Use the two actual disk files from the
archive; direct ZIP launching is not part of STX support.

For original Atari ST glyphs, optionally place `agi-font-atarist.bin` in the game
directory. It is a 2,048-byte raw 256-character 8x8 bitmap. The loader also accepts
the alternative GEM font file `agi-font-atarist-system.fnt`. Without a supplied
font, the compiled PC-BIOS fallback is used and the game remains playable.
These proprietary font assets are not included in the source repository.

The owner completed the game,confirmed the swimming correction,and explicitly
authorized removal of the unstable designation. Only the pinned early KQ2 ST1.0
detection entry is promoted; this does not broaden support to other ST revisions
or authorize release publication.
