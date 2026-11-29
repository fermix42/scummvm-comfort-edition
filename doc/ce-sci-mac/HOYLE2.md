# Hoyle 2 Macintosh comparison — November 29, 2026

This addendum replaces the original audit's Hoyle 2 local-data limitation.
The owner supplied `hoyle_book_vol_2.sit` after the initial audit was published.
It does not replace the audit's D + B assessment with a compatibility claim.

## Identity

Extraction completed successfully, preserving native resource forks. Both
game-data identities exactly match the existing Macintosh detection entry:

| File | Size | MD5 of first 5,000 bytes |
|---|---:|---|
| `RESOURCE.MAP` | 1,728 | `1af1d3aa3cf564f93477c9f87e53f495` |
| `RESOURCE.001` | 482,882 | `b73b8131669d69d41a326415e4519138` |

The original executable's `Hyl2` resource identifies **Sierra Interpreter
0.021, April 24, 1991**, preceding Hoyle 1's 0.022 and SQ3's 0.024.
The original `.rsrc`, data files, external patches and bundled solitaire
layouts remain unchanged. All extraction/hash receipts are retained privately
with the existing issue-39 validation material.

## Identification and dispatch comparison

Hoyle 2 has vocab 999, and its vocab 900 does not pass the SCI1-style test.
The read-only native-process probe confirms `Sci::g_sciVersion == 2`, meaning
SCI0 late. Hoyle 1 instead selects enum 3, SCI01, through the no-vocab-999
fallback. This is concrete comparison evidence against either globally
forcing Macintosh to SCI0 or treating both editions as equally misidentified.

The original 0.021 kernel table uses the same SCI0 file-operation insertion
as 0.022 and 0.024. All 114 targets were recovered with relocation checks.
Its slot 0x70 targets Graph at CODE1:`8092` (the later supplied originals
target `809a`). Its display-mode and accumulator globals match the pinned
0.022 layout. Four bounded original-machine-code probes confirm Graph(2)
returns 16 for a zero mode word and 2 for mode words 1, 2 or 65535. All return
normally and change no non-stack bytes except the accumulator. This is a
third original-executable fixture, not a model of the desired result.

The diagnostic scanner checks all 287 resource entries/identities, including
methods 0 (15 entries), 1 (255) and 2 (17). All decode. The 45 distinct scripts
contain 139 code blocks and 346 static kernel calls, with no instruction-
boundary errors. There are 27 Graph call sites. Static counts are not
dynamic reachability or complete semantic verification.

## Native comparison

The same preserved coordinate-corrected candidate used for Hoyle 1 and SQ3
was used, with fresh owned native-CLI profiles. Its executable identity is
unchanged. Hoyle 2 detects correctly, renders its title, responds to eight
common inspection requests, and quits normally with exit 0. No
MemorySegment-signature failure occurs.

A separate run verifies the SCI0-late enum and sends ordinary Return down/up
events to advance beyond the title. Screenshots and native transcripts are
retained with the validation receipts. After an additional bounded wait, the
captured selection/menu view still contains overlapping title and selection
text. The screenshot establishes that observation, not its exact root cause
or original-rendering equivalence. The SCI game-state adapter still
reports unsupported, so visual observations and transport responses are
reported separately from semantic assertions. These are bounded comparison
tests, not a playthrough or an audio/save/lifecycle qualification.

## Effect on the plan

- The missing-data dependency for this Hoyle 2 release is resolved. Reference
  OS/UI execution and the other detected SQ3 variant remain gaps.
- WP1 now has a real nearby original that is correctly classified. Keep its
  SCI0 kernel/feature behavior while correcting the Hoyle 1 fallback.
- The same 480×300 map/window/transition source remains shared. A correct
  interpreter classification and successful startup do not clear WP2/WP3.
- Shared audio, preference I/O, original random semantics, menus, and lifecycle
  contracts still need their own measured acceptance criteria. Do not infer
  them from the website's supported status or a title screenshot.

No production behavior was changed for these comparisons. The existing
coordinate correction, prior receipts and owner-facing installations remain
preserved. Issue #39 remains open.
