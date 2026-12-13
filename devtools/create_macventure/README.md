# MacVenture engine data

Run `python3 devtools/create_macventure/create_macventure.py` from the source
checkout to rebuild `dists/engine-data/macventure.dat`. Use `--verify` to check
the distributed archive, or `--output PATH` to create a disposable copy.
The shell entry point delegates to the same generator. No external ZIP utility,
commercial game data or system resources are needed.

The archive keeps the existing fourteen Macintosh BMP member names at its root.
Their checked-in BMP sources match the accepted distributed members exactly;
older source BMPs differed from those members. Archive generation uses these
sources directly and does not rerender or derive the Macintosh frames.

The `amiga/` members are independently supplied CE resources:

- `version`: `1` followed by LF. This versions the Amiga payload contract only.
- `classic-topaz8.font`: the exact 2,732 bytes formerly in
  `graphics/fonts/amiga_classic_topaz.h`, without a wrapper or conversion.
  This is an eight-row, fixed-eight-pixel Amiga font header and bitmap with
  relative offsets, Latin-1 glyphs and its existing trailing default glyph.
  Source/remake attribution and GPL font exception: `LICENSES/Topaz.txt`.
- `normal-pointer.mvcp`: lossless serialization of the former CE normal pointer
  into the existing MVCP format: magic, big-endian uint16 width, height, hotspot X
  and Y; four RGB palette entries; one byte per indexed pixel. Dimensions are
  16 by 11, hotspot (0, 0), transparent index 0. GPL-3.0-or-later, CE-authored.

`resources.json` records every member's SHA256. Deterministic ZIP metadata,
ordering and stored payloads make generation byte-identical across Python/zlib
versions. Intentional
asset changes require reviewing the source hashes and Amiga payload version and
loader checks together. Runtime rejects absent, stale, truncated or altered
Amiga members with an instruction to replace the matching `macventure.dat`.
There is no per-asset code fallback that could hide an old archive.
Windows retains the existing whole-bundle `BUILTIN_RESOURCES` fallback used by
Macintosh. A valid built-in archive can satisfy a missing external archive; an
external archive takes precedence and an old or damaged one is rejected.

The shared Amiga font reader copies validated external data. Its other built-in
Topaz 8/9 resources remain available to their existing users. The original game
font `fonts/topaz6/8`, busy pointer, commands and other game artwork continue to
come from the original game installation; they must never be added here.
