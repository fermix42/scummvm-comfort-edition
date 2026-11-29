# Macintosh SCI0 implementation audit — issue #39

Audit dates: November 28–29, 2026, America/Phoenix. This is an implementation
assessment, not a compatibility announcement or an implementation approval.
[Issue #39](https://github.com/fermix42/scummvm-comfort-edition/issues/39)
must remain open.

[Hoyle 2 comparison addendum](HOYLE2.md), November 29: the supplied volume 2
now fills the local-data gap and provides a correctly classified SCI0-late
comparison. Its interpreter is 0.021; startup is not a rendering qualification.

## Decision

**D + B: an interpreter-identification/dispatch defect in Hoyle 1, together
with targeted completion and qualification of early Macintosh graphics.**
There is substantial reusable implementation: resource containers and
decompressors, SCI16 scripts/objects/VM, kernel implementations, a 480×300
renderer, input translation, and native Macintosh sound synthesizers. The
evidence does not support A (only isolated bugs in a qualified complete
implementation). Nor does it establish C (a substantially missing Macintosh
SCI0 engine requiring wholesale reconstruction).

The immediate failure described as `MemorySegment(2)` is **not an absent
persistent-memory operation**. The supplied original interpreter dispatches
kernel slot `0x70` to **Graph**, and operation 2 is a color-count query.
ScummVM selects the wrong kernel family because it identifies these resources
as SCI01. Fixing individual signatures, adding a fake return to MemorySegment,
or repeatedly patching the next crashing call would conceal the common cause.

There are also independent, shared graphics defects and a documented missing
SQ3 display mode. Getting Hoyle 1 through startup will not establish complete
Macintosh SCI0 support. Later Macintosh SCI1, SCI1.1, and SCI32 use different
resource, font, cursor, audio, and kernel paths; their existing support must
be preserved, not folded into a universal “Mac fix.”

Recommend a **bounded Macintosh SCI0 support/qualification parent**, linking
#39 and the work packages in [PLAN.md](PLAN.md), covering Hoyle 1, Hoyle 2 and
both detected SQ3 variants. Do not create a broad Macintosh-engine rewrite or
speculative per-TODO issues. No new issues were created during this audit.

## Preservation and provenance

- CE source baseline: `d652119508a1bb5da91e0311914c18b84f506cf7`.
- Upstream base: `v2026.4.0`,
  `7d2709da5136866589f7602f5f5a7b17de03420e`.
- Current upstream comparison pinned to
  `ee5df686441e37ab56d8e757feea0f059410af4a`, fetched during the audit.
- The existing uncommitted `engines/sci/graphics/ports.cpp` correction remains
  intact: three physical-height reads changed to script-height reads, with
  explanatory comments (five added, three removed lines). This audit adds no
  production behavior changes. It does not commit unrelated Mohawk work.
- Sixteen pre-existing modified Mohawk source files and unrelated untracked
  Mohawk research files were left intact. The local candidate therefore is
  not described as a clean, release-ready checkout.
- Preserved baseline executable SHA256:
  `3e53e406ce6a30206b98330218d15cfbbed7b52c67f46ad973bcb0085650d858`.
- Preserved coordinate-corrected candidate SHA256:
  `69db8a3938b238799215c0a1647cf6bb158749c7f5bf51aa88532c6813c3627a`.
- That candidate was built using the workspace-root
  `run-build-release-cleanenv.ps1`: Visual Studio 2022 BuildTools, generated
  `build-scummvm/scummvm.sln`, Release/x64, shared vcpkg dependencies and the
  script's S: mapping. Build receipt: zero warnings, zero errors. No fresh
  build was needed for this documentation/diagnostic-only audit.
- Original SIT, original resource files, accepted profiles, saves, and both
  owner-facing installations were not modified. Separate copied game data
  and owned native-CLI roots were used for experiments.

Private receipts remain in the existing workspace validation directory
`validation/issue39-hoyle1-mac/`, including the original investigation,
baseline executable/PDB, candidate executable/PDB, build log, source patch,
native transcripts, screenshots, extracted resources and reference analysis.
Those proprietary files and native disassembly are not committed here.
[EVIDENCE.json](EVIDENCE.json) retains compact non-binary results.

## Evidence boundaries

| ID | Evidence | What it establishes | What it does not establish |
|---|---|---|---|
| E1 | Original Hoyle SIT extraction, sizes and detection hashes | Identity of the supplied recognized Macintosh release | Whole-game playability or disk provenance beyond this supplied copy |
| E2 | Baseline native process, isolated log, call stack and read-only PDB global inspection | Graphics startup assertion; `Sci::g_sciVersion == 3` (`SCI_VERSION_01`) | A run of the upstream executable |
| E3 | Coordinate-corrected native run, with and without external patches | Gets beyond graphics initialization; same wrong-dispatch fatal at `cardGames::init` offset `0023` | Macintosh gameplay, save, sound or input qualification |
| E4 | Original resource-fork CODE0/1/256/257 analysis and twelve bounded 68000 probes | Original table targets and Graph(2) behavior in interpreters 0.021, 0.022 and 0.024 | Macintosh OS execution or complete native-engine equivalence |
| E5 | Read-only resource/script scanner | All supplied SCI0 resource entries decoded; script boundaries/call-site inventories | Every branch is reachable; every VM instruction has original-equivalent semantics |
| E6 | Upstream source/history/PR/bug/compatibility review | Inherited code, support boundaries and historical qualification evidence | Absence of undiscovered bugs or exhaustive historical coverage |
| E7 | Preserved DOS control and fresh SQ3 Macintosh intro smoke test | Normal DOS title/render/quit; SQ3 intro/render/quit on the candidate | Completing any game or validating SQ3's missing text mode |
| E8 | Full SCI TODO/error candidate scan and targeted call-path inspection | Relevant source defects and bounded uncertain paths | That generic error handlers are missing Macintosh functionality |

No Macintosh OS emulator, licensed ROM/system disk, full-game reference run,
or broad differential VM test suite was configured in this audit. The pure
Graph(2) branch has no OS dependency, so its machine-code execution could be
established without those materials. OS/UI/audio/lifecycle equivalence remains
explicitly unverified rather than blocking the rest of the audit.

## Original dialect and the dispatch diagnosis

The interpreter resource in the supplied Hoyle executable identifies **Sierra
Interpreter 0.022, May 6, 1991**. SQ3's supplied MacBinary executable identifies
**0.024, May 13, 1991**. These are Macintosh revision numbers, not DOS
`0.000.xxx` versions and not evidence that their entire dialect is SCI01.
Their scripts use little-endian SCI0 resource/script blocks; their Macintosh
resource forks and native machine code use big-endian structures. Endianness
must be chosen per format, not globally swapped for the platform.

Hoyle 1's detection hashes (MD5 of the first 5,000 bytes) are:

| Resource | Bytes | Detection MD5 |
|---|---:|---|
| `RESOURCE.MAP` | 8,706 | `e96963c2e34b21e2680fdaafb5d00a40` |
| `RESOURCE.001` | 611,892 | `37b23afcf940ddbccfbe0b44080d9bc2` |
| `RESOURCE.002` | 591,233 | `37b23afcf940ddbccfbe0b44080d9bc2` |

`ResourceManager::detectSciVersion()` sees old LZW/EGA resources, no old
script header, no vocab 999, and a vocab 900 that passes `hasSci1Voc900()`.
It selects SCI01. Read-only symbol inspection of the actual baseline process
confirms the enum value, independently of the diagnostic scanner.

`Kernel::loadKernelNames()` inserts FOpen, FPuts, FGets and FClose at
`0x29`–`0x2c` only for SCI0 early/late. SCI01 omits the insertion. The
original executable instead has the SCI0 layout:

| Slot | Original/SCI0 identity | CE-selected SCI01 identity |
|---:|---|---|
| `29` | FOpen | SaveGame |
| `2d` | SaveGame | DoSound |
| `31` | DoSound | FirstNode |
| `40` | Random | GetDistance |
| `5c` | MemoryInfo | SetMenu |
| `70` | Graph | MemorySegment |

The scanner finds **45 used differing slots, containing 524 of 902 static
kernel call sites**, in the 80 unique Hoyle scripts. These are code sites,
not dynamic call counts. First-map-entry selection mirrors the resource
manager; 62 duplicate view entries have differing payloads and remain a
resource-selection research item. No duplicate scripts differed.

The correction must establish a coherent dialect/feature profile, including
the sound driver selected by the version, rather than remap only `0x70` or
assume all Macintosh releases require SCI0 semantics. LOFS, opcode widths,
old-graphics behavior, resources and sound have separate existing feature
detection. Changing the version can affect all of them.

There is also a dependency between the two observed startup symptoms:
`GameFeatures::detectGfxFunctionsType()` forces the newer graphics functions
for SCI01, while SCI0 late performs further script analysis (explicitly
including Hoyle). Wrong generation selection can therefore expose the port
height defect through a different initialization path. The retained height
correction fixes coordinate consistency; it does not independently establish
that the original Macintosh port-origin/graphics-function profile is correct.

### The original operation, fully bounded

The original VM indexes its kernel pointer table at A5−`0xb90` (CODE1 offset
`0xb8a`); CODE256 supplies the initialized A5 data and CODE257 its relocations.
The Hoyle 1 and SQ3 tables place slot `0x70` at CODE1 offset `0x809a`;
Hoyle 2 0.021 uses `0x8092` with the same operation contract. It is a
graphics dispatcher with branches matching Graph operations, including
color count, lines, saved rectangles and redraws. The distinction between
A5-relative jump entries and CODE1-relative pointers was checked; this is
not an isolated byte-pattern guess.

For operation 2, the original branch reads one integer operation argument,
returns **16 when the display-mode word is zero and 2 when nonzero**, via the
16-bit SCI accumulator. It does not read a buffer argument, allocate memory,
transfer ownership, create persistent state, or perform I/O. In the bounded
probes the only changed bytes outside the call stack are the accumulator.
All three functions return normally with the caller's argument still on the stack.
Modes 0, 1, 2 and 65535 were tested in 0.021, 0.022 and 0.024 under a 68000 CPU
model. This is original machine-code execution, not a Python reimplementation
of its result. It is also not execution of a full Macintosh application.

The existing `kGraphGetColorCount` already implements the corresponding native
engine query. A 2-color renderer still needs its own supported-mode contract;
returning 2 while drawing a 16-color scene would not be equivalent.
The actual `kMemorySegment` buffer in `kmisc.cpp` is unrelated to this call.
See [KERNELS.md](KERNELS.md) for all recovered slots and [GRAPH-CONTRACT.md](GRAPH-CONTRACT.md) for the identified Graph
suboperations, including the limits on their semantic verification.

## History and upstream comparison

1. [2010 initial SCI0 Mac audio](https://github.com/scummvm/scummvm/commit/6eedb73dba118910198b5d0d727e56ad91052ee4)
   explicitly described the audio as incomplete. It is historical context,
   not evidence that today's rewritten driver is equally incomplete.
2. [Hoyle 2 detection, 2010](https://github.com/scummvm/scummvm/commit/c5959bb179201d3c4eda48968c57468a01664a4d)
   adds MD5s; it is not a qualification receipt.
3. [SQ3 bug #6484](https://bugs.scummvm.org/ticket/6484) adds the exact four-volume
   variant available locally. The developer explicitly says Mac versions are
   not supported; the reporter gives May 13, 1991 and floppy version 1.1,
   distinct from in-game version 0.016. Closing that detection report did not
   establish compatibility.
4. [480×300 work, 2014](https://github.com/scummvm/scummvm/commit/94160a28e37326237abf990d280a211349197060)
   and [further work](https://github.com/scummvm/scummvm/commit/72e6a9eeab1082892e5d77fabc4f0b50f839615a)
   implement real scaling paths. The latter changes port widths and picture
   dimensions to script coordinates while leaving window-manager heights in
   physical coordinates. This explains the retained local correction.
5. [2016 pixel optimization](https://github.com/scummvm/scummvm/commit/209907d01ea2ddfb2ec4bdc252bbd010ed67171d)
   contains the present `getPixel` x/y defect. This is an inherited regression,
   not proof that no earlier version could ever render correctly.
6. [2020 SQ3 unstable change](https://github.com/scummvm/scummvm/commit/85d60167826b43cdbc7491df8647ff4652ee1708)
   explicitly says the required display mode is unimplemented and text is not
   drawn. Its separate LSL6 native-menu finding belongs to later SCI1.1.
7. [2020 new sound drivers](https://github.com/scummvm/scummvm/commit/8529d2649b0650cbd543b94ee5bb2e73bf9cba26)
   replaced the earlier implementation; do not infer current audio coverage
   solely from the 2010 note.
8. [Hoyle 1 PR #2579](https://github.com/scummvm/scummvm/pull/2579) adds only a
   detection entry. Its discussion contains a merge acknowledgment and no
   playable-game qualification. The absence of unstable/unsupported flags
   therefore does not establish full support.
9. [Original eXo report](https://github.com/exoscoriae/eXoScummVM/issues/70)
   records the graphics assertion in 2020, reaffirmed for 2.6.1/development
   2.7 in January 2023.
10. [Mac fonts PR #4394](https://github.com/scummvm/scummvm/pull/4394) and
    [graphics-driver PR #6003](https://github.com/scummvm/scummvm/pull/6003)
    distinguish later Mac font support from unfinished Mac graphics-driver
    migration. The latter's discussion includes actual later-Mac testing and
    a previously uncompletable Castle of Dr. Brain defect. Neither is a
    qualification of early Mac SCI0.

Official [2026.4.0 Hoyle 1 compatibility](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle1/)
lists Amiga, Atari ST and DOS, omitting Macintosh. Its
[2.6.1 page](https://www.scummvm.org/compatibility/2.6.1/sci:hoyle1/) does the
same. [Hoyle 2](https://www.scummvm.org/compatibility/2026.4.0/sci:hoyle2/)
lists Macintosh, while [SQ3](https://www.scummvm.org/compatibility/2026.4.0/sci:sq3/)
explicitly excludes it. “Excellent” on the Hoyle 1 page applies to the listed
platforms. Website notes can themselves lag implementation: some later titles
still say no high-resolution fonts despite the 2022 font work. Status and
source evidence must remain separate.

No evidence reviewed establishes that Hoyle 1 Macintosh was ever fully
playable in ScummVM, and no formal abandonment decision was found. The
defensible description is **detected without demonstrated qualification,
on a partially completed early-Mac graphics path**, with subsequent inherited
regressions. It is not defensible to claim it was once complete or that all
Macintosh SCI work was abandoned.

At the pinned current master, `kernel.cpp`, `kernel_tables.h`, `kmisc.cpp`,
`resource.cpp` and `ports.cpp` match the upstream release baseline exactly.
Current `screen.h` retains the x/y defect and `transitions.cpp` retains the
unscaled blackout rectangle. The current `screen.cpp` difference examined
adds `bitsGetMask`, not a correction to these paths. Hoyle 1's detection entry
remains unflagged. CE's resource change adds `.LIB` to a patch-name exclusion;
its SQ5-specific screen/VM changes do not explain these identified defects.
CE does have other shared event/TTS/save changes, so this audit does not claim
to exclude every possible CE-specific regression in untested paths.

## Systematic coverage and confirmed findings

The [coverage matrix](COVERAGE.md) and [machine-readable matrix](coverage.json)
cover detection, resources/forks/patches, compression/endianness, scripts and
objects, VM, kernel identity/signatures/suboperations, segments/lifetimes,
graphics/maps/windows/fonts/UI, input, audio/timing, patches/workarounds,
settings, save/restore/restart and shutdown. Each row gives original expected
behavior, current coverage, evidence, affected variants, dependencies,
corrective work and a verification strategy. Unverified implementation is
not labeled complete.

Confirmed defects, kept separate from suspected gaps:

- **F1 — identification/dispatch:** Hoyle 1's SCI01 classification selects
  a different kernel table from its original interpreter. Runtime enum,
  original dispatch, resources and scripts agree on this finding.
- **F2 — port coordinates:** the retained correction addresses physical
  heights used as script bounds. Baseline and corrected startup receipts
  establish the failure and its removal for the tested Hoyle release.
- **F3 — map reads:** the 480×300 branch of `GfxScreen::getPixel` uses `y`
  for both axes, although `putPixel480x300` uses x and y separately. Calls
  through `getVisual/getPriority/getControl` reach drawing, collision and
  `GfxCompare::isOnControl`. Horizontal positions on the same row incorrectly
  sample the same point. Source-confirmed; scene-specific runtime impact
  has not been measured. Current upstream also contains it.
- **F4 — blackout rectangles:** `GfxTransitions::copyRectToScreen` computes
  `upscaledRect`, then calls `clearRect(rect)`. `GfxDriver::clearRect` passes
  that rectangle directly to the backend. Source-confirmed mismatch in the
  scaled blackout branch; not every game uses every transition.
- **F5 — display-mode coverage:** original Graph(2) has distinct 2/16-color
  modes, while the default EGA driver reports 16 and has no explicit early
  Mac mode selection. SQ3's unsupported display/text requirement is documented
  upstream. Exact mode/text/dither behavior still requires original reference
  captures; this is a targeted completion package, not a guessed patch.

Important uncertainties and exclusions:

- Mac0 audio controller `0x4d` is an explicit TODO whose use has not been
  established in these games. Do not count an audible failure as confirmed.
  The adjacent patch-loading FIXME specifically concerns **Amiga**, not a
  confirmed Macintosh defect. Driver selection under the corrected dialect
  must nevertheless be verified.
- SCI0 `kRandom` has documented legacy differences, and Hoyle has one
  one-argument and 76 two-argument call sites. The original Mac contract for
  the one-argument case is unresolved; do not apply DOS 0.530 semantics by
  analogy or count deterministic shuffling as qualified.
- Graph's original no-op cases are not registered in the shared subop table.
  Actual use has not been established. [KERNELS.md](KERNELS.md) records this
  without classifying it as the cause of a crash.
- `replaceMacCursor` in the default driver is fatal, but native SCI1.1 cursor
  entry points and icon-bar/resource paths are not automatically applicable
  to SCI0 cursor resources. Later-Mac font/KQ5 TODOs, SCI32 platform kernels,
  AIFF/QuickTime/Robot TODOs and unused debugger stubs are not added to the
  early-Mac completion scope without call-path evidence.
- Hoyle 1/2 do not offer normal gameplay save/restore according to the
  existing guest-addition policy; the supplied Hoyle scripts have no direct
  SCI0 SaveGame/RestoreGame calls. Preferences (`HOYLE.SET`, `NAME.SET`) are
  a real file-I/O/lifecycle requirement, distinct from a savegame system.
  SQ3 save/restore/restart and menu-state recovery still require testing.
- The generic menu-state serialization TODO is not proof of a Hoyle defect;
  early-Mac menu parity remains unverified. Generic native SCI menus already
  exist. The later LSL6 native-menu gap must not be transplanted to Hoyle.

## Inventory and validation

[TITLES.md](TITLES.md) lists all **33 Macintosh detection entries, across 31
game IDs**, their source-derived families, exact known interpreter versions,
flags, official compatibility and local-data/verification limits. Only four
entries (Hoyle 1, Hoyle 2 and two SQ3 variants) are the early 480×300 scope.
Hoyle 2 was absent from the checked package at the initial audit; the newly
supplied SIT is now verified and tested in [HOYLE2.md](HOYLE2.md). Its website
status still does not substitute for subsystem qualification.

The source scan records 850 candidate lines, including fatal-error paths; this
search index is not a defect count. The read-only [audit tool](../../devtools/ce/audit_sci_mac.py) performs source
inventory, SCI0 map/header validation, LZW/Huffman decoding, script code-block
instruction walking and kernel call-site enumeration. It understands raw,
AppleDouble and APPL MacBinary resource forks. Its original-code probes are
restricted to identified CODE1 hashes and use the original code bytes.
It emits metadata only and accepts an explicit output path.

```text
python devtools/ce/audit_sci_mac.py --game <extracted-Hoyle-directory> --original <Hoyle.rsrc> --probe-original --python-deps <Unicorn-package-directory> --output <validation-output.json>
python devtools/ce/audit_sci_mac.py --game <SQ3-Mac-directory> --original <SQ3.bin> --probe-original --python-deps <Unicorn-package-directory> --output <validation-output.json>
```

| Check | Result | Qualification limit |
|---|---|---|
| Original Hoyle extraction/detection | All three sizes/MD5s match | Supplied release only |
| Hoyle resource scan | 1,450 entries, 726 identities; all methods 0/1/2 decoded | Independent diagnostic implementation, not native runtime coverage |
| Hoyle script scan | 80 unique scripts, 227 code blocks, 902 call sites, no decoding-boundary errors | Static coverage only |
| SQ3 script scan | 123 unique scripts, 841 code blocks, 2,373 call sites, no decoding-boundary errors | Supplied four-volume 0.024 release only |
| DOS diagnostic control | 223 code blocks, 848 call sites, no decoding-boundary errors; vocab900 does not trigger the Mac false-positive result | Static scanner control, distinct from the preserved native DOS run |
| Original Graph(2) | Twelve normal returns across three original interpreters, expected 16/2 results, accumulator-only non-stack changes | Original leaf code under Unicorn; no Macintosh OS |
| Baseline Hoyle native run | Graphics assertion; SCI01 enum observed | Expected failure, not a compatibility pass |
| Corrected Hoyle native runs | Both reach wrong-dispatch signature error | No gameplay qualification |
| Preserved DOS control | Eight inspections, title image reviewed, exit 0 | Startup/render/quit only; receipt predates this audit |
| Fresh Hoyle 2 Mac comparison | 287 resource identities, 45 scripts, 346 call sites; SCI0-late enum observed; responsive title/input/quit | Overlapping menu/selection text observed; no whole-game qualification |
| Fresh SQ3 Mac native run | Eight inspections, intro image reviewed, exit 0 | No complete text/UI/audio/save qualification |

The native SCI inspection adapter explicitly reports `unsupported` for game
state. Successful common inspections do not prove a room, card game or save
was reached. The corrected Hoyle process exits before an inspection can
qualify gameplay. Nothing in this report treats such limits as passed tests.

The implementation order and measurable acceptance criteria are in
[PLAN.md](PLAN.md). The architecture can accommodate this work through existing
feature selection, native kernels, graphics drivers and engine state; neither
OS emulation inside the engine nor speculative game-specific bypasses are
required. Remaining work is concentrated but must be qualified across the
early-Mac family and protected against other-platform regressions.
