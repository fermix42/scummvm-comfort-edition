# Original kernel 0x70: operation contracts and verification limits

The initial Hoyle 1 and SQ3 originals place kernel 0x70 at CODE1:809a.
The subsequently supplied Hoyle 2 0.021 table places it at CODE1:8092.
Its branch structure matches Graph, not MemorySegment. This table records all
operations identified in that routine. A branch/target match is static evidence,
not proof that each native suboperation already matches the original.

Arguments below include the operation word. Shared native signatures exclude
that word after suboperation dispatch. `acc` means the interpreter accumulator.
An unspecified return is deliberately not invented. The diagnostic fixtures
do not contain the original machine-code bytes.

| Op | Original evidence / expected behavior | Shared native behavior | Classification and needed evidence |
|---:|---|---|---|
| 0 | Falls through without a handled branch; detailed invalid-op contract unqualified | No registered suboperation | Unresolved — additional evidence required; no real use established |
| 1 | Branch returns without modifying acc | No registered suboperation | Partially implemented compatibility surface; original no-op is static evidence, but use not established |
| 2 | One integer op, no buffer; returns 16 for zero display-mode word, 2 for nonzero | `kGraphGetColorCount`, empty payload signature, returns driver color count | Original behavior implemented and verified only in the bounded reference probes; CE routing is Incorrect interpreter identification or dispatch, and 2-color mode coverage is separate |
| 3 | Branch returns unchanged acc | No registered suboperation | Partially implemented compatibility surface; no-op use not established |
| 4 | Reads endpoints/color/map arguments and calls original line renderer | `GraphDrawLine`, `iiiii(i)(i)` | Implemented but not verified against original Mac line/map behavior; WP2 |
| 5 | Branch returns unchanged acc | No registered suboperation | Partially implemented compatibility surface; use not established |
| 6 | Branch returns unchanged acc | No registered suboperation | Partially implemented compatibility surface; do not infer DOS draw-pattern behavior for this branch |
| 7 | Rectangle/mask arguments and saved-bits helper; stores resulting word in acc | `GraphSaveBox`, `iiiii`, returns native saved-bits handle | Implemented but not verified; original handle ownership/lifetime and mask details need reference execution; WP2/WP6 |
| 8 | Translates saved-bits argument and calls original restore helper | `GraphRestoreBox`, `[r0!]`, restores saved bits | Implemented but not verified; invalid/stale/null handle cases and post-restore lifetime unqualified; WP2/WP6 |
| 9 | Rectangle and original background-fill helper | `GraphFillBoxBackground`, `iiii` | Implemented but not verified; pen/map state and return behavior need oracle; WP2 |
| 10 | Rectangle and original foreground-fill helper | `GraphFillBoxForeground`, `iiii` | Implemented but not verified; WP2 |
| 11 | Rectangle, mask/color/map fields and original fill helper | `GraphFillBoxAny`, `iiiiii(i)(i)` | Implemented but not verified; optional stack arguments are particularly important; WP2 |
| 12 | Rectangle/update helper with additional mode argument | `GraphUpdateBox`, `iiii(i)` (different SCI1.1 form exists) | Implemented but not verified; Mac-specific map/argument behavior must be established; WP2/WP3 |
| 13 | Rectangle and original redraw helper | `GraphRedrawBox`, `iiii` | Implemented but not verified; full redraw versus stale-map behavior; WP2 |
| 14 | Two arguments passed to priority helper | `GraphAdjustPriority`, `ii` | Implemented but not verified; priority bands/maps; WP2 |
| 15+ | No corresponding original branch identified in this interpreter | SCI1.1 has an additional saved-hires-box operation 15 | Not applicable to the confirmed early-Mac contract; do not import later semantics without evidence |

For operation 2, normal return, argument consumption, accumulator result and
memory effects were observed by executing original code in a bounded Unicorn
68000 environment. Word values 0, 1, 2 and 65535 were supplied to the
display-mode global, with only operation 2 in the argument frame. All twelve
probes across the three originals returned. No non-stack memory changed except the accumulator, so there
is no allocated block, ownership transfer or persistent buffer for this query.
This does not claim instruction-for-instruction production equivalence or
Macintosh OS execution.

The original C wrapper receives a pointer to the descending SCI argument frame
(argument count at the pointer and operation immediately below it). The probe
uses this actual calling convention; it does not pass a fabricated buffer to
satisfy CE's wrong signature. The modes are logical state-word values, not a
claim that the original UI offers four display modes.

The source currently has native implementations for the real drawing
operations, so “missing all Graph operations” is false. Conversely, their
existence cannot establish Macintosh clipping, map sampling, optional
arguments, handle lifetime, return values or display parity. The audit's WP0,
WP1, WP2, WP3 and WP6 acceptance gates cover these distinctions.

Related source: `engine/kernel.cpp::loadKernelNames`,
`engine/kernel_tables.h::kGraph_subops`, `engine/kgraphics.cpp`,
`graphics/paint16.cpp`, `graphics/ports.cpp`, `graphics/screen.*`.
The separate `kmisc.cpp::kMemorySegment` operations 0/1 copy an engine-owned
buffer across restart/restore. Their state and lifetime are not evidence for
this Graph query and must not be extended as a startup workaround.
