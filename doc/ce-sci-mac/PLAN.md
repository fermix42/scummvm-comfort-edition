# Corrective implementation plan

This plan follows the [completed implementation audit](README.md). It is not
authorization to claim compatibility. The retained coordinate correction is
the only existing production change. Prefer native shared behavior selected
by demonstrated dialect features; do not add MemorySegment operation 2.

## Dependency order

```text
WP0 reference contracts and test fixtures
 ├─ WP1 interpreter features and kernel table
 ├─ WP2 map/port/transition coordinate consistency
 └─ WP3 original display modes and text
       WP1 + WP2 + WP3 → WP4 UI/input/settings
       WP0 + WP1       → WP5 audio/timing
       WP1 + WP4       → WP6 persistence/restart/shutdown
       WP1–WP6         → WP7 cross-platform qualification and support flags
```

WP2 can be researched/tested before WP1, but full-game acceptance depends on
both. WP3 requires an original display/text oracle, not a successful screenshot
from a partially corrected engine. No numerical completion estimates are used.

## WP0 — Pin dialect/reference contracts

**Complexity:** moderate research; already partly completed by the audit.
**Scope/files:** `devtools/ce/audit_sci_mac.py`, this audit, optional diagnostic
fixtures outside source. The supplied Hoyle 2 Macintosh data now provides the 0.021 reference; see
[HOYLE2.md](HOYLE2.md). Obtain the other SQ3 variant when legitimately available. Preserve original files and
use hashes to identify versions. Extend original-code probes to the actual
used kernel/subop contracts, especially Random, text metrics, priority queries,
settings, and native audio controller allocation. Keep reference executables,
ROMs, game bytes and disassembly private.

**Expected behavior:** distinguish 0.022, 0.024, unknown Hoyle 2, resource
layout, kernel family, LOFS/VM behavior, graphics-function generation and
sound generation. Use an original Mac emulator where an OS/UI/audio oracle
is needed; do not require it for pure leaf functions already probed.
**Dependencies:** none. **Risks:** confusing game version 0.016 with SQ3
interpreter 0.024; treating static code as reachable or models as execution.
**Tests/acceptance:** all recovered dispatch slots resolve with checked
relocations; each new original probe has a pinned identity and normal return;
read/write/argument bounds are recorded. Missing data or OS execution stays an
explicit qualification gap. Maintain the twelve Graph(2) passes across three original interpreters and
all resource/script diagnostic checks.

## WP1 — Correct interpreter identification and kernel selection

**Complexity:** moderate implementation, high regression sensitivity.
**Scope/files:** `resource/resource.cpp`, `engine/features.{cpp,h}`,
`engine/kernel.{cpp,h}`, `engine/kernel_tables.h`, `detection_tables.h` if a
proven variant annotation is required. The unqualified family choice must
not be based solely on “Macintosh” or on interpreter version strings.

**Expected behavior:** Hoyle 1 dispatches 0x29–0x2c to SCI0 file operations,
0x31 to DoSound and 0x70 to Graph. Select a coherent profile rather than
patching each call. First establish whether correcting the global SCI version
to SCI0 late preserves all demonstrated features. If this release combines
old kernels with newer parser/resource characteristics, model kernel family
as a separate detected feature instead. Do not globally change SCI01's
table: DOS/Amiga transitional games legitimately use it.

**Dependencies:** WP0; input data are read-only. **Risks:** file operations
misrouted to SaveGame, altered LOFS, graphics-function behavior, auto-selected
Mac0/Mac1 audio, parser assumptions, signatures and restore compatibility.
**Automated tests:** pin the observed false SCI01 heuristic; assert the entire
selected name table for supplied originals, not just 0x70; execute real native
calls with original-compatible argument frames. Test a real DOS SCI0, DOS
SCI01 and Amiga/Atari ST controls, plus available later Macintosh titles.
**Acceptance:** no MemorySegment signature bypass; all 45 used differing
slots have the correct original family; script/feature decisions and audio
selection are recorded; Hoyle reaches its actual game-selection interface and
normal gameplay through ordinary input. Merely advancing to a new failure
does not close this package.

## WP2 — Shared 480×300 coordinate and map consistency

**Complexity:** moderate/high because maps affect both rendering and game logic.
**Scope/files:** `graphics/screen.{cpp,h}`, `ports.cpp`, `compare.cpp`,
`paint16.cpp`, `picture.cpp`, `view.cpp`, `transitions.cpp`, graphics drivers.

**Expected behavior:** script-space port/window bounds remain 320×200;
physical pixel operations use 480×300; x and y remain independent in map
reads; writes and queries agree; scaled blackout operations clear the intended
physical rectangle. Preserve the current port correction. Validate priority
and control maps, vector edges, fills, sprites, clipping, saved bits, and
all actually used transitions as one subsystem rather than separate crash fixes.

**Dependencies:** WP0; WP1 for complete native scenarios. **Risks:** changes
to shared map access, odd/even 3:2 rounding, off-by-one edges, collision masks,
draw order and saved rectangles; accidental effects on 640×400 later Mac and
PC-98/Korean drivers.
**Automated tests:** actual native GfxScreen fixtures with asymmetric x/y
patterns, all three maps, corner/odd/even coordinates, read-after-write and
OnControl queries; compare full/partial redraws and blackout bounds; exercise
original-referenced vector/fill examples. Test original and patched height
paths, known scroll transitions and non-upscaled controls.
**Acceptance:** independent horizontal/vertical samples; no out-of-range
scaling-table access; map query results match their intended pixels and
reference collision masks; correct scaled blackout/save/restore regions;
no non-Mac regression. Source-level detection of the typo alone is not a
runtime pass.

## WP3 — Original display modes and text coverage

**Complexity:** high; largest unresolved reference-dependent package.
**Scope/files:** `graphics/drivers/{init,default,common}.*`, appropriate native
Mac SCI0 driver if warranted, `screen.*`, `scifont.*`, `text16.*`,
`palette16.*`, `engine/kgraphics.cpp`. Keep SCI1/1.1 font integration separate.

**Expected behavior:** implement/select the original early Mac display modes
required by the games, including the SQ3 text mode documented upstream as
missing. Color-count queries must agree with rendered output. Establish
original dither/black-white policy, font metrics, scaling, background erase,
control text and update rectangles before implementation. A 16-color native
mode may be a valid supported mode; do not advertise 2-color behavior without
its actual rendering contract.

**Dependencies:** WP0 reference captures and WP2 coordinates; WP1 for Hoyle.
**Risks:** replacing a game-used mode with a superficially similar scaler,
double scaling fonts, treating later native Mac fonts as SCI0 behavior,
breaking SCI1 hi-res fonts/cursors/icon bars.
**Tests/acceptance:** original-vs-CE glyph/line-wrap/button-size fixtures;
visible text, status and menus in representative Hoyle/SQ3 screens; clear and
redraw text without damage; Graph(2) agrees with each supported mode;
document unsupported modes explicitly. Qualify all available early Mac interpreters
and Hoyle 2 before claiming a shared implementation complete.

## WP4 — Menu, input and preferences integration

**Complexity:** moderate, possibly higher if original menu semantics differ.
**Scope/files:** `graphics/menu.*`, `controls16.*`, `cursor.cpp`,
`coordadjuster.cpp`, `event.cpp`, `engine/{kmenu,kevent,kfile}.cpp`,
`engine/file.cpp`. Reuse SCI/native GUI behavior where it satisfies the
original functional contract; recreating the Macintosh desktop is unnecessary.

**Expected behavior:** actual card-game selection, text entry, mouse targets,
keyboard actions and menu item state; 3:2 pointer conversion at edges and odd
pixels; pause/quit/menu routing; preference read/write and failed/cancelled I/O.
Treat `HOYLE.SET`/`NAME.SET` as settings, not game-save slots.
**Dependencies:** WP1–WP3. **Risks:** click misalignment, consumed keyup events,
menu state versus script state, writing into game data, or incorrect Mac-to-PC
button/modifier assumptions.
**Tests/acceptance:** ordinary native-CLI inputs reach and leave each Hoyle
activity menu; asymmetric point/rectangle hit tests; accepted/cancelled text
entry; cold restart preserves intended preferences under an owned portable
root and does not alter source assets; all shipped UI actions have an
original-behavior fixture or a documented scope decision. Generic TODOs about
keyup are not presumed to be actual game failures without such a fixture.

## WP5 — Audio contracts and scheduling

**Complexity:** moderate/high research and signal comparison.
**Scope/files:** `sound/music.cpp`, `sound/soundcmd.cpp`,
`sound/midiparser_sci.cpp`, `sound/drivers/amigamac0.cpp`, `macmixer.*`,
`resource/resource_audio.cpp`, relevant `GameFeatures` sound detection.

**Expected behavior:** choose the correct Mac0 synthesizer/patch-bank path,
not merely a GM fallback. Establish 4-voice/channel allocation, controller
0x4d use, sample/envelope behavior, cues, stop/pause/restart, timing and music/
effects coexistence against original drivers. The old Amiga patch-loading
FIXME is not automatically a Macintosh requirement.
**Dependencies:** WP0 + WP1. **Risks:** mixing driver generations, MIDI/device
selection assumptions, callback lifetime, cue timing and audible regressions
on Amiga/DOS. This audit establishes no new audible defect from byte presence.
**Tests/acceptance:** deterministic captured native audio for representative
tracks/effects compared with original reference within documented functional
tolerance; cue/order/stop/pause tests; lifecycle tests under repeated load and
quit. Resolve controller applicability from parsed tracks or reference
execution. Record explicit non-applicability if unused; do not implement
speculative hardware behavior just because a TODO exists.

## WP6 — Persistence, restart, shutdown and ownership

**Complexity:** moderate; can expose high-impact regressions.
**Scope/files:** `engine/{state,segment,seg_manager,kfile,savegame}.*`,
`graphics/ports.cpp`, `sound/*`, `guest_additions.cpp`, meta-engine hooks only
where required. Apply the existing CE portable-storage and save-slot policies.

**Expected behavior:** Hoyle preferences survive intended restarts; no normal
savegame feature is invented for Hoyle 1/2. For SQ3, validate real native
save/restore, restart and shutdown, including menu, map, script and sound
state. Do not add persistent MemorySegment state for the Graph call.
**Dependencies:** WP1 + WP4; WP2/WP3 for rendering comparisons and WP5 for sound.
**Risks:** reserved-slot writes, destructive autosave-before-restore, menu
state loss, dangling segments/audio callbacks, application state outside the
executable/owned root, incompatible legacy saves.
**Tests/acceptance:** rejected reserved-slot writes before I/O, manual save,
cold restore with original/rebuilt scene and actor state, restart with
appropriate lifetimes, repeated normal quit without hangs. Verify autosave
only if advertised; preserve legacy saves and accepted profiles. Run required
storage/save policy checks whenever those areas change. Missing gameplay
state adapters require narrow read-only instrumentation, not arbitrary script
mutation or fabricated save data.

## WP7 — Qualification, detection flags and documentation

**Complexity:** moderate orchestration; depends on earlier contracts.
**Scope/files:** targeted native test drivers, `detection_tables.h`,
compatibility/readiness documentation and the audit evidence. Preserve the
existing DOS receipt as historical evidence and add fresh receipts for the
final candidate rather than relabeling the old run.

**Expected behavior:** a bounded acceptance suite proves required shared
subsystems and actual representative gameplay without substituting exhaustive
manual playthroughs. Keep #39 open until its own acceptance passes.
**Dependencies:** WP1–WP6. **Risks:** equating detection or startup with support,
copying a website's broad rating to an untested variant, or using receipts
from a different executable.
**Tests/acceptance:** Hoyle 1 menus and representative play across its activity
types; Hoyle 2 comparison; SQ3 intro/text/control maps, a normal room, input,
save/cold restore/restart; DOS/Amiga/Atari ST/real SCI01 controls and available
supported SCI1/1.1 Macintosh controls. All receipts name data identity,
executable, renderer, actual boundaries and remaining gaps. Change testing/
unsupported flags and published compatibility only when justified. Separate
remaining manual/reference-data gaps from implemented native tests.

## Scope control

The existing SCI architecture has places for each correction. Introduce a
new feature/profile or driver only when it expresses original shared behavior
more accurately than changing a known common contract. No full platform
emulator belongs inside production SCI, and no blanket Macintosh version
override is justified.

The parent issue should track these packages and link #39, not duplicate
unrelated SCI32/native-font work. If reference testing later shows that the
missing display mode is outside an explicitly accepted supported mode and
Hoyle 2 needs no shared changes, the parent can shrink; the current evidence
does not justify declaring those questions resolved. No release publication,
installation, issue closure or unqualified compatibility claim is part of
this audit.
