# Implementation coverage matrix

Each classification is bounded to the evidence in the row. A declared native
implementation without original/native equivalence evidence remains unverified.
The full structured matrix contains original expectation, current behavior,
source functions, evidence IDs, affected variants, corrective work, dependencies
and verification strategy for every row: [coverage.json](coverage.json).

Evidence IDs and confirmed findings F1-F5 are defined in [README.md](README.md).
Work packages and acceptance criteria are defined in [PLAN.md](PLAN.md).
[GRAPH-CONTRACT.md](GRAPH-CONTRACT.md) expands every identified Graph operation;
[KERNELS.md](KERNELS.md) inventories all recovered original kernel targets.

| ID | Subsystem | Classification | Current coverage / required work |
|---|---|---|---|
| C01 | Recognition and release identity | Implemented and verified | All three resource hashes/sizes match the explicit Macintosh entry. No unsupported/testing flag; this is recognition, not qualification. WP7: align flags/compatibility only after qualification. |
| C02 | Interpreter generation and feature identification | Incorrect interpreter identification or dispatch | Original old-kernel layout conflicts with runtime SCI01 enum 3; no vocab999 plus SCI1-style vocab900 triggers the heuristic. WP0/WP1: coherent feature profile; do not force all Macintosh or alter SCI01 globally. |
| C03 | Macintosh resource forks and native executable metadata | Implemented but not verified | Common MacResManager support exists; scanner reads raw/AppleDouble/APPL MacBinary references. Native early-Mac executable loading is not fully qualified by the reference parser. WP0: direct native fork fixtures and format checks; preserve metadata without requiring unrelated later icon resources. |
| C04 | SCI0 volumes and external patch selection | Partially implemented | Native loader reaches script0; all map entries decode independently. First-entry selection is explicit; 62 duplicate Hoyle view entries differ. External patch removal does not change wrong-dispatch failure, but audio precedence remains unverified. WP0: characterize alternate view copies and audio patch precedence; no asset modification. |
| C05 | Compression and byte ordering | Implemented but not verified | Existing native LZW/Huffman implementations and endian macros exist. Independent scanner decoded every supplied entry using methods 0/1/2, with correct headers/sizes. No full native resource-byte equivalence test was run. WP0: compare native decoder outputs with pinned metadata; do not globally byte-swap all Mac data. |
| C06 | Script loading, relocation and objects | Implemented but not verified | 80 Hoyle and 123 SQ3 scripts decode; actual Hoyle reaches cardGames::init and SQ3 runs its intro. Native loader/relocator exists, but full object/lifecycle equivalence is unverified. WP0/WP1/WP6: characterize LOFS/class and restart boundaries before changing global version. |
| C07 | VM instructions, operand widths and LOFS | Implemented but not verified | Shared SCI16 VM and independent feature detectors exist; diagnostic instruction walking has no boundary errors. This is not a differential execution test of every opcode. CE adds guarded SQ5 and legacy-jump logic. WP0/WP1: preserve opcode widths/LOFS and characterize differing original arithmetic/stack cases. |
| C08 | Kernel function identity and table selection | Incorrect interpreter identification or dispatch | All 114 reference targets recovered per original; selected SCI01 table differs at 73 slots, of which 45 are used at 524 Hoyle static sites. Most original function semantics remain unexecuted. WP1: correct family once, not 45 signature exceptions. |
| C09 | Graph(2) identity, arguments, return, ownership | Incorrect interpreter identification or dispatch | Existing GraphGetColorCount is available but the actual call is routed to MemorySegment. Eight original leaf executions return as expected, with accumulator-only non-stack changes. WP1 route to Graph; WP3 make reported color count agree with supported rendering mode. |
| C10 | Other original Graph suboperations and signatures | Partially implemented | Shared drawing/saved-bits implementations exist; omitted no-op registrations and Mac optional arguments are not fully qualified. See GRAPH-CONTRACT.md for every identified branch. WP0/WP2: classify each used subop and validate handles/maps, including null/stale state. |
| C11 | Persistent MemorySegment buffer as a fix for this call | Not applicable | kmisc operations 0/1 and EngineState buffer implement a different kernel; extending them would address the wrong function. No MemorySegment(2) implementation; retain existing other-dialect behavior. |
| C12 | Segments, heap allocation and saved-bits lifetime | Implemented but not verified | SCI16 segments/hunks/garbage collection exist and load real scripts; original saved-bits/invalid-reference edge cases and lifecycle are not fully verified. WP0/WP2/WP6: establish and test ownership before any persistence change. |
| C13 | Vector rendering, sprites, filling and 3:2 scaling | Partially implemented | Dedicated vector and pixel code exists; original 2014 scaling work and a current fidelity TODO show incomplete qualification. SQ3 intro renders but not equivalent rendering of all scenes. WP2: original-referenced vectors, fills, sprites, clipping and map behavior as one subsystem. |
| C14 | Visual, priority and control reads | Implemented incorrectly | getPixel uses y in the horizontal term for 480x300. getVisual/getPriority/getControl feed drawing, comparison and OnControl. Source defect exists in CE/base/current master; no scene impact quantified. WP2: correct sampling with original map contract; no production change in this audit. |
| C15 | Window bounds, clipping and screen updates | Implemented incorrectly | Baseline physical 300-row window-manager bound yields script row210 beyond map table. Preserved getScriptHeight correction advances Hoyle startup. Other window paths are unqualified. WP2: retain correction, cover nested windows, borders, saved bits, screen edges and menu origins. |
| C16 | Scaled blackout and transition rectangles | Implemented incorrectly | The code computes upscaledRect but passes rect to clearRect, whose backend uses physical coordinates. Source-confirmed; per-game transition reachability/impact not qualified. WP2: original-referenced blackout/reveal and scroll fixtures. |
| C17 | SQ3 original display/text mode | Missing implementation | Upstream explicitly marks SQ3 unstable for unimplemented display mode/no text; generic 480x300 rendering and font functions alone do not fill that contract. WP3: original mode/text contract, not a superficial scaler replacement. |
| C18 | Fonts, text metrics and controls | Partially implemented | SCI resource fonts and 480x300 putFontPixel exist. Their complete equivalence is unverified; SQ3 display path remains incomplete. Later native Mac font support is a separate implemented family. WP3: glyph and metric oracles; preserve later Mac fonts/fallbacks. |
| C19 | Menus and Macintosh interface behavior | Implemented but not verified | Shared SCI menus/controls exist. Original early-Mac menu argument/state parity and lifetime unverified. Later LSL6 native-menu limitation is not automatically a Hoyle failure. WP4: trace actual AddMenu/GetMenu/SetMenu/MenuSelect and ownership. |
| C20 | Mouse, keyboard, events and cursor | Implemented but not verified | Coordinate conversion and SCI0 cursor resources exist. Native semantic adapter is unsupported; no game-specific input acceptance has passed. Keyup TODO is generic; later Mac native cursor stub not proven reachable here. WP4: edge/asymmetric click and key/modifier fixtures against original behavior. |
| C21 | Sound synthesis, music and patch banks | Implemented but not verified | Dedicated Mac0/Mac1 synthesizers and sample mixer exist. Global version affects driver selection. Controller0x4d TODO has no established game-use evidence; nearby patch FIXME is Amiga-specific. GM fallback startup is not audio qualification. WP0/WP5: correct generation and deterministic original/native audio comparisons. |
| C22 | Timing, ticks and event scheduling | Implemented but not verified | kWait/kGetTime, event update throttling and audio timers exist. Native runs respond/quit; exact original scheduling and pause behavior not compared. WP0/WP5: establish observable timing/order constraints. |
| C23 | Legacy Random and other DOS assumptions | Unresolved — additional evidence required | Shared kRandom documents incomplete early-DOS behavior. Hoyle has 76 two-argument sites and one one-argument site. Original Mac contract at that site has not been executed. WP0: reference-call probes and reachability analysis before any change. |
| C24 | Game-specific script patches/workarounds | Implemented but not verified | Hoyle1 patch table is a demo event patch, not Mac platform completion. SQ3 intro Display workaround exists. Other source TODOs are not evidence of missing Mac0 implementation. WP0/WP7: inventory actual native patch matches per edition, no game-specific bypass for dispatch. |
| C25 | Preference files and cold persistence | Partially implemented | General native file functions exist but supplied scripts select them via SCI0 slots that CE currently misnames. Startup never qualifies preference I/O. WP1/WP4/WP6: native portable preference contract, distinct from save slots. |
| C26 | Normal gameplay saving in Hoyle1/2 | Not applicable | GuestAdditions deliberately excludes Hoyle1/2 save/restore patching; supplied Hoyle scripts have no direct SCI0 SaveGame/RestoreGame sites. Retain policy unless original contrary behavior is demonstrated; test preferences instead. |
| C27 | SQ3 save, restore and menu-state persistence | Implemented but not verified | Common SCI16 serialization and native save/restore APIs exist; generic full-menu-state TODO remains. No actual SQ3 save/cold restore was qualified here. WP6: real native save/restore after display/input correctness, obey CE save/storage policy. |
| C28 | Restart and shutdown lifetime | Implemented but not verified | Native SQ3 and DOS quits complete with exit0. Hoyle candidate fails before normal gameplay; cold restart and callback/segment lifetime have no equivalence pass. WP6: repeated restart/quit with original lifetime contracts and owned profiles. |
| C29 | Later Macintosh SCI1/1.1/SCI32 paths | Not applicable | Existing native fonts, Mac resource compression, palettes/icon bars, SCI2.1 kernels and save/video variants are inventoried; many later entries are unstable. They were not executed in this audit. Regression controls in WP7; keep their own incomplete work separate. |

## Candidate-scan interpretation

The scanner recorded 850 TODO/FIXME/stub/unsupported/fatal-error candidate
lines across SCI, retained in [source-candidates.json](source-candidates.json).
This is a search index, not 850 defects. The matrix reflects targeted tracing
of reachable families and the actual supplied resources and kernel calls.

Invalid-resource bounds, null/stale handles, signature errors and unsupported
operations are not automatically missing Macintosh functionality. Later-Mac
icon-bar/palette requirements, SCI32 platform/CD/video paths, unused debugger
stubs, non-Mac MIDI/device TODOs and Amiga patch policy are excluded from early
Mac scope unless a used early-Mac call path is demonstrated. Code existence
and a clean scan do not prove original-equivalent behavior.

Unresolved areas include early-Mac Random, audio controller allocation,
view-copy selection, optional Graph arguments/handle ownership, menu-state
lifetime and precise raster/font behavior. These have explicit reference
and acceptance tasks rather than speculative production changes.

The November 29 [Hoyle 2 comparison](HOYLE2.md) supersedes its earlier
local-data limit. It confirms a correctly selected SCI0-late comparison and
adds four original Graph(2) probes, without clearing shared rendering gaps.
