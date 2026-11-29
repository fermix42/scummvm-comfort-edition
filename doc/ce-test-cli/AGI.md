# AGI timing inspection

## Original-versus-compiled-CE fixtures

`agi_fixtures` is an opt-in AGI V1 test command with at most 128 fixed cases:
`move_step`, `distance`, `speed`, `parser`, `room_entry`, `palette`, `picture`,
`scalar_vm`, `view_clip`, `cels` and the fixed `rng_*` suites below.
It invokes the existing compiled
handlers/parser on separate fixture objects. It temporarily uses and restores
the engine's variable/flag arrays, speed, horizon, ego and RNG state while the
engine/audio are paused;
the live dictionary is copied. It requires an initialized silent engine. No
arbitrary opcode/program, object/variable index, path or persistent state write
is accepted. Unknown fixture kinds, out-of-byte numeric values and parser input
over the edition limit (79 bytes for this ST revision, 38 for other V1 editions) are rejected. These are isolated contract tests, not live-state
editing or full subsystem integration qualification.

`room_entry` exercises the production coordinate helper, not the whole room
transition. `palette` reads the active backend palette, normalized to ST 3-bit
components. `picture` accepts one existing resource number per request for the
exact ST edition, decodes real resource bytes through a local production
PictureMgr, returns both logical planes and restores the live planes. It does
not display the picture, change the image stack or retain resource-cache edits.
The original-versus-compiled plane corpus runner is
`devtools/ce/agi_atarist_picture_differential.py`.

`cels` accepts one existing view-resource number and runs the production decoder
into a private temporary view, then the production sprite blitter for every cel
against black and white backgrounds at x=8/y=100, priority 14 over priority 4.
It returns cropped logical visual/priority pixels, restores both live planes,
frees temporary view data and never edits the live resource cache. Original
`agi_atarist_cel_oracle.py` executes the actual ST metadata routines and 16-color
blitter, verifies doubled physical pixels, and saves private normalized crops.
`agi_atarist_cel_differential.py` compares the entire 186-view/946-cel corpus.
Overlaps, sorting, control pixels and restoration remain separate contracts.

`view_clip` exercises the production clipping helper on a local object. The
original oracle stubs only cel-metadata lookup to isolate coordinates/flags.
`scalar_vm` executes a fixed suite of 12 commands and seven conditions with
byte inputs, not a caller-selected opcode. Commands return all variable bytes;
conditions return their actual result. Script decoding/scheduling are separate.

The exact-edition `rng_raw`, `rng_script`, `rng_direction`, `rng_startup`,
`rng_wander` and `rng_follow` suites accept controlled 16-bit seeds in isolated
fixtures. Streams have exactly 512 outputs; startup/motion are bounded single
operations. Output state and raw draw counts are returned and live RNG state is
restored. There is no live seed setter. Native read-only `st_rng_seed` and
`st_rng_draws` support ordinary cold-restore/F9 lifecycle tests against original
CPU advances. Native initial entropy replaces XBIOS; exact entropy equivalence
is not claimed. The original shared recurrence and two warmups are retained.

`devtools/ce/test_kq2_atarist_debug.py` reaches logic 99 using the game's own
"fast talk" command and ordinary movement. It exercises numeric input, variable
display, indirect assignment and inventory acquisition with normal key events.
`--original-numeric` compares entered values against captures from
`agi_atarist_numeric_oracle.py`; no CE source formula supplies the expectations.
Numeric input capacity is three characters (the original capacity four includes
the terminator), with ASCII-space skipping and decimal-prefix byte conversion.
Escape's original stale-stack result is not reproduced; CE leaves the variable
unchanged under the owner's explicit safe-native handling instruction. This is
a documented intentional difference, not a claim about an original safe value.

`devtools/ce/agi_atarist_differential.py` executes original M68000 cases and
compares them with that compiled endpoint. It records executable identities,
all normalized results and the first divergence. Proprietary dictionary inputs
and original CPU results remain in private validation roots. The older audit's
CE source-model predictions are deliberately excluded from expected outputs.

See the [Atari ST interpreter fidelity audit](AGI-ATARIST-FIDELITY-AUDIT.md)
for the original dispatch ledger, reproducible CPU/resource audit and confirmed
remaining differences. Working game paths are not full interpreter qualification.

The normal executable's opt-in native CLI can launch detected AGI games with
`engine:"agi"`, their normal game ID, and the detected platform (`coco3`,
`atari`, `dos`, etc.). Detection is still
required. No platform override bypass or resource mutation is provided.

`inspect.adapter` reports started/completed logic-cycle counters, current
room/logic, script variable 10 (`time_delay`, or V1's internal speed level), player control, sound enabled,
music-wait count/current elapsed/last elapsed milliseconds, and the first 32
animated or drawn screen objects (ID, position, view, loop, cel, cycle time).
These are observations, not commands. Inspecting does not advance a counter.

The [Atari ST KQ2 V1 pilot](KQ2-ATARIST.md) adds read-only `inner_loop`
(`-1` when inactive), `last_print` and `print_serial` observations. V1 also
reports its first 32 raw variables and its persistent `v1_logics` schedule.

`monitor_type` reports the actual AGI variable 26. CGA RGB in v2/v3 games
reports 1, while the earlier composite/booter path reports 0. This read-only
field does not change the game's monitor setting.
In V1, slot 26 is a game variable; do not interpret it as a monitor diagnostic.

`sound` reports current resource and playback status. For the CoCo3 generator,
`sound.generator` reports the last resource, number of starts, actual queued
note count, raw duration sum, selected duration units per second, and queued
microseconds. Durations are counted in the existing playback loop without
changing its scheduling or its existing KQ3 interpreter heuristic.

For Atari ST V1, `sound.generator` exposes the YM2149 driver name, update count,
position, playback state, register-write count and trace hash. See the
[original Atari driver analysis and corpus checks](AGI-ATARIST-SOUND.md).

AGI's `advance.frames` means completed `interpretCycle()` calls. Blocking music
does not complete a cycle. Inspect and input remain available through the
normal event loop during that wait. Use numeric ScummVM key events (Enter 13,
Right 275), with distinct down/up requests. The MI4 logical adapter is not an
AGI input API. No desktop input is used.

`resource_messages` with integer `logic` (0–255) inspects a detected game's
normal decoded logic messages, returned as a UTF-8 `messages` array. It uses
the production resource loader/decoder without executing the script. A resource
that was already loaded remains loaded; one loaded for inspection is unloaded
after copying its messages. The command accepts no paths or file-write options.
Other engines report unsupported. This inspection does not modify gameplay
variables, flags or object state.

`can_save` and `can_load` report the production runtime availability checks.
The native `save` (integer `slot`, string `description`) and `load` (integer
`slot`) commands call the normal engine APIs at safe points. Slots must be
0–999; manual writes to autosave slot 0 are rejected. Tests exercise periodic
autosave through an isolated profile's normal `autosave_period` setting, not
through a special autosave command.

## CGA RGB regression — November 25, 2026

The v2/v3 CGA path uses the original PCXC odd/even picture masks and PCXO
view mapping. Picture conversion happens at drawing time, before flood-fill
and sprite composition; display conversion expands the stored pixel pair.
Sprites reserve the original unused pattern for transparency, so opaque
colors that collapse to the same RGB pattern as the original clear color
remain visible. PreAGI and v1/booter behavior is retained.

`test/common/agi_cga.h` checks the original PCXC results across every picture
row and all PCXO opaque patterns against the reserved transparent value.
The independent fixtures come from the shipped KQ1, KQ2, SQ1, SQ2 and LSL1
drivers, whose color tables are identical.

Private evidence is under the workspace's `validation/cga-rgb-20261125`.
The original KQ1 DrawPic and PCXC machine code is executed in a 16-bit CPU
emulator against each game's actual picture resources. Native CLI captures
use actual game rooms (KQ1 castle, KQ2 beach, SQ1 Arcada corridor, SQ2 platform
sequence), not title screens. Background comparisons exclude the inspected
sprite rectangles and software cursor, and normalize SDL RGB565 channel
rounding back to the four palette indices. This is an original-routine pixel
comparison, not a claim of a complete original game run under DOSBox.
Movement/background restoration, hires 2x2 pixel replication and an unchanged
EGA scene are checked separately. Per-executable hashes and results remain in
the local evidence receipts; no original binaries or game data are tracked.

## CoCo3 pilot, November 25, 2026

Evidence root in the private workspace:
`validation/coco3_sound_investigation`.
Candidate executable SHA256:
`5ca0a08b7fb49ad5a58598f5f874f3f689b4cb671268bb2a3190a75b963b73a5`.
The clean-environment Release build passed with zero warnings/errors.

`probe.py` ran 32-second headless observations for standalone and collection
versions of Black Cauldron, Gold Rush, King's Quest II, Manhunter 1,
Manhunter 2 and Mixed-Up Mother Goose. `summarize.py` aggregates the sampled
intervals; `verify.py` checks the resulting assertions. JSONL transcripts retain
native requests/responses, executable identity and read-only window checks.

- All 12 processes launched as CoCo3 using SDL's dummy video driver.
- 29 sampled uninterrupted music waits had zero completed logic-cycle changes
  and zero changes to the reported objects. This is a sampled observation,
  alongside the source-defined blocking behavior, not proof of every game scene.
- Black Cauldron's same title sound queued 23.449992 seconds in both variants;
  observed completed waits were approximately 23.8 seconds including output
  buffering. Afterward the scripts resumed naturally.
- Outside music, the Black Cauldron opening ran at 39.77 cycles/s standalone
  versus 10.09 cycles/s collection. Logic 107 changes `assignn(10,0)` to
  `assignn(10,2)`. This matches the normal engine's delay scheduling.
- Manhunter 2 is the identical-data control: approximately 10.02 versus
  10.03 cycles/s in its opening. Other rates include scene-specific waits and
  must not be interpreted as universal game-speed benchmarks.
- All six pairs' decoded sound resource bytes are identical. Several scripts
  differ, including explicit speed assignments. Compression/message encoding
  differences must not be mistaken for changed executable logic.
- `interruption.py` tests Enter during music for both Black Cauldron and KQ2
  variants, continues into gameplay, then injects Right and advances eight real
  cycles. All four cases resume and move the player normally. An initial harness
  assertion incorrectly assumed Black Cauldron started in room 1; the corrected
  assertion uses its actual room 8. Historical failed-attempt logs are retained.
- No test process exposed a visible window. The accepted Test executable,
  profiles, saves and game assets were not replaced or edited.

This pilot tests normal startup, sound completion/interruption and selected
movement. It is not a full playthrough, a hardware-emulator comparison, an
audio fidelity assessment, proof of the KQ3 duration heuristic for every port,
or AGI save/load/persistence acceptance. No sound-blocking or gameplay-speed
behavior was changed.

## Collection caption regressions

`validation/coco3-caption-fixes` records native production-decoder checks for
KQ2 logic 115 and Mixed-Up Mother Goose logic 43. The collection captions are
plain text in resources whose packed and unpacked sizes are equal. The decoder
skips decryption only for their exact platform/game/resource/size/payload MD5
identities. Standalone captions retain their normal decoding.

The final clean-environment Release build passed without warnings or errors.
Four native cases verify both standalone and collection captions, repeat
inspection, unchanged gameplay state during a music wait, and invalid resource
arguments. A changed-payload negative case retains normal decryption. A separate
already-loaded logic-0 case verifies repeat inspection and normal gameplay
continuation afterward. All runs use the hidden native interface.
# Additional fixed Atari ST fixtures

`agi_atarist_original_restart.py` controls the custom Hatari CLI directly,
boots the original protected disks, and waits for new-room/restart flags to
clear after original F7/Return. `--skip-intro` separately checks the skipped
opening. CE preserves the owner's requested F5 save/F7 restore/F9 restart/F2
recall; original ST uses F3 save/F5 restore/F7 restart. The native RNG lifecycle
test now requires `--original-restart-report` from a settled valid original run.
Its target comes from that report, rather than assuming restart replays the title.

`inventory_conditions` compares HAS/OBJ.IN.ROOM for fixed object0 and caller
byte location/room; `inventory_commands` runs fixed GET/DROP and verifies other
inventory entries/names unchanged. The inventory vector/count are restored.
`controller_condition` reads slots0..19 in boolean states, with TTS disabled.
It does not dispatch input; addresses beyond the original20 entries are separate.
`position_condition` accepts signed16-bit `x_word`/`y_word` for a temporary ego
position and evaluates fifteen fixed rectangles. Ego state is restored.
`key_system_slots` observes production named KEY/RESTART setters across fixed
key/restart/cycle-clear stages. It never restarts the game or pumps input.
Raw variables, flags and host key latch are restored before returning.

`text_substitution` uses fourteen fixed one-line templates and a local parser
copy bound temporarily to the production formatter. It accepts parser input,
not caller templates. `logic_text` loads one existing logic into a detached
temporary cache slot, uses the production decoder/decrypt/formatter/wrapper,
and restores the owner's exact cache pointers and directory record before
returning. It executes no logic commands, displays no text and pumps no events.
Its `strings_hex` response preserves all message bytes, including unusual table
references. Word/substitution and CR-to-LF character-stream comparison do not
qualify console rasterization, pagination or key waits.

`sprite_sort` builds two local entries through production entry construction and
sorting, then frees their background buffers. Inputs are two priorities0..15,
two Y positions0..167 and two fixed-priority bits. It reads an existing loaded
view flag without changing the view cache. This does not build or replace live
lists. The `parser` fixture additionally returns preserved word spellings and
the first unknown token; it does not draw text or compare message layout.

`sprite_overlap` draws two fixed 2x1 cels through production `drawSprites`, then
calls production `eraseSprites` on its local list. Inputs select two priorities,
background priority, order, transparency bits and a fixed control-pixel tail.
It compares the three overlapping pixels and asserts whole logical-plane
restoration, then restores the owner's planes. It never changes live sprite
lists. List filtering/sorting and animation publication are separate contracts.

`sound_driver` loads one existing sound into a local instance of the production
driver, with a recording register sink. It accepts one case only, resource
number, `value` enabled 0/1 and `value2` stop tick 0/2/17. It never touches the
live mixer, completion flag or sound cache. Responses include tick-stamped
register events, final registers, natural completion and silence ticks.
Explicit-stop completion is a SoundMgr integration concern and is excluded
from this driver's completion comparison. PCM and host timer cadence are separate.

`motion_bounds` compares the production candidate-position clamp; it does not
establish collision or full movement-loop equivalence. `said_vm` compares raw
v9/v11 input and accepted state. `font` reads the initialized font's 2048 bytes;
glyph equality alone does not establish text layout equivalence.
`sprite_priority` probes fixed one-pixel transparency, control-priority and ego
hidden-state combinations. `view_flags` decodes a fixed asymmetric two-loop cel
for every header flag byte. Neither establishes sprite sorting or overlap.

`rng_all_states` accepts exactly one case and returns three fixed binary tables
(hex encoded), one four-byte record per 16-bit input state: output, next-state
high byte, next-state low byte, raw draw count. It checks raw, script and
direction kernels; it does not accept arbitrary programs or change the live RNG.

`condition_flow` accepts only byte variable inputs `value`/`value2`. It runs twelve
fixed predicate patterns with ten fixed signed offsets each, returning predicate
result and next instruction position. Branch destinations are never executed.
The local program and VM pointer/context are restored before gameplay resumes.
This fixture does not qualify whole-script execution, calls or scheduling.


`have_key` runs three fixed IF/HAVE.KEY programs with zero, one or two NOT
markers, each evaluated four times against one of eight fixed translated queues.
`resource` selects that fixed queue, `value` supplies raw restart byte15, and
`value2` 0/1 selects no service or one normal disabled-input service before the
predicates. It accepts no caller key codes or bytecode. Requires exact edition,
silent initialized stable VM, no active inner loop, empty owner queue and TTS off.
The queue, mouse, host key latch, controllers, prompt enable flag and VM context
are restored, in addition to the common variable/flag/ego/RNG mementos. It pumps
host input only within the isolated native test process; concurrent human input
is outside this fixture's controlled-input assumptions.

`agi_atarist_have_key_differential.py` executes the original complete IF path,
condition and queue at base0 and observed full-system load base0x1b018 with PRG
relocations applied. Keyboard3510 and joystick3660 hardware fetch return empty;
preloaded translated events are real queue records. `--disabled-service` adds
original69de before the predicates. This does not qualify input translation,
enabled service draining, repeat, joystick hardware or full controller actions.
Original event-pointer low-byte NOT behavior is preserved for the verified queue
alignment, rather than assuming every condition returns a canonical boolean.
`test_kq2_atarist_skip_intro.py` requires a valid original skipped-intro report;
it compares the settled native beach target after Enter through normal input.


`condition_markers` uses eight fixed AND/OR patterns with literal FC/FD/FE/FF
operands. It shares the condition-flow variable inputs and fixed signed offsets.
`agi_atarist_condition_flow_differential.py --markers` runs the matching suite. All expectations come from the full
original VM, with no helper stubs. Only the next fetch is observed; branch
bodies remain unexecuted. The native short-circuit scanner retains a host bounds
check for unterminated resources; malformed out-of-resource original RAM reads
are outside the equivalence claim. All12 actual marker-valued operand sites in
the supplied corpus are sole-predicate equaln(v142,255) IFs; no affected authored
multi-predicate runtime site has been established.


`position_valid` compares production `checkPosition` on a local object with
signed16-bit `x_word`/`y_word`, byte width/height/horizon and boolean ignore-horizon.
It returns validity and whether the local object stayed unchanged. Common
mementos restore the temporary global horizon. No graphics, collision, resource,
fix-position search or live object mutation occurs. Out-of-screen/zero-size
values qualify only the pure predicate, not downstream graphics access.

`agi_atarist_position_valid_differential.py --actual-cel-shapes` independently
walks all186 original views/946 cels to generate boundary inputs for all178
unique width/height pairs. This adds13,976 predicate comparisons (actual maximum
width49,height75), alongside the default15,960 synthetic/signed-overflow cases.
The two suites count comparisons, not a claim of distinct/exhaustive full-state
inputs. Original293c runs without helper stubs; no downstream invalid-coordinate
graphics access is executed by either fixture.


`collision` uses two fixed objects with eight contact/crossing geometries,
all drawn/animated/ignore-object combinations and equal/distinct IDs. `value`
selects geometry0..7; `flags`/`drawn` select three-bit subject/other switches;
`value2` selects same ID0/1. It temporarily backs/replaces the entire object
table, calls production `checkCollision`, verifies no object changes, then
restores exact owner object bytes/pointers. No sprites, resources, graphics or
input are processed. Original1d62 uses two explicitly registered list entries;
active-list construction/lifecycle and unregistered drawn objects are separate.

The collision fixture's `old_count` 0/1 optionally executes the fixed production
stop.motion command on object1 before collision. The original extension runs
actual opcode28 dispatch, asserts that both registered pointers/count remain
unchanged, then executes1d62. Returned other-object flags also compare command
state. This does not qualify all active-list membership/lifecycle behavior.


`priority_check` compares production priority/water/trigger testing on a local
object. It backs/restores only the priority-plane span it temporarily fills;
visual pixels, resources and owner objects stay unchanged. `value`, `value2`,
`old_count` select three priorities0..15; `stationary`1 instead fills a uniform
span of `width`1..49 (mixed mode requires width3). `resource` selects automatic,
fixed4 or fixed15; `flags` selects ignore-blocks/on-water/on-land; `ego` selects
object0 versus1; `y` is0..167. Debug ignore-triggers must be off. Raw v4/v10 are
temporarily initialized17/23 so non-ego preservation and ego updates can compare.
The default initialized priority table is the fixture's controlled assumption.
Original1bec initialization and1c10 predicate execute without helper stubs.
Mixed three-pixel controls, all168 default priority rows and uniform spans for
all39 widths present among946 actual cels are covered. Consistent cel width /
CE xSize is required; malformed zero widths and custom-band lifecycle are separate.


`rng_motion_phase` runs four fixed animate.obj registration sequences over dummy
object0 and two wandering NPCs1/2. Inputs select seed, animated-bit pair, previous
position equality and old wander count. It executes actual production animate
commands then `checkAllMotions`; objects, block-active flag, variables/flags and
both RNGs are restored. Cycling, blocking, resources, position update and graphics
publication are not executed. Original1516 uses actual animate dispatch, with
background-size22f8 / allocation3c82 helpers stubbed to private buffers and
position/graphics3ec0 skipped. The observed registration count/pointer sequence
is asserted before actual pre-motion execution. Native stepTimeCount is fixed1.
This compares effects of scheduling on both NPCs and RNG, not whole-loop motion
or save-state/register-list lifecycle completeness.

`agi_atarist_motion_phase_differential.py --ascending-only` isolates192 eligibility
cases. The full768-case matrix must remain visibly failing while reverse/duplicate
registration order is unresolved; its per-sequence counts prevent confusing the
eligibility correction with complete scheduling qualification.

`agi_atarist_object_lifecycle_oracle.py` is original-only. It executes actual
arena reset3d3a/availability update3d54 and allocator3c82 (no stubs), two world-init
2ea8 cases (listed UI/resource/allocation stubs), and room-transition417c only
through4218 (sound stop stubbed, before loading/entry). Earlier3d3a stub labels
were corrected: it resets the heap arena, not world state or a timer.2ea8 initializes
world state. Original addresses and earlier bounded results are unchanged.
The room prefix preserves pointer slots beyond active count; do not replace this
with a guessed compact list or claim post-resource/whole-room equivalence.


## Atari ST registration lifecycle and save compatibility (F27)

For the experimental KQ2 ST VERSION1.0 target, registration is an ordered list
with aliases, an active prefix, and a retained tail. Startup and confirmed
restart initialize `[0]`. New room clears drawn/view/cel state of the old active
prefix, sets ego flags `0x70`, resets active count to one, and retains every slot.
`animate.obj` overwrites the next active slot without truncation or deduplication.
Pre-motion AI visits the retained null-terminated sequence; collision and sprite
collection use the active prefix. The modern host capacity is 256 versus eight
original pointer slots. Host-only step counters do not suppress original ST AI.

Read-only inspection exposes `st_registration_legacy`,
`st_registration_count`, `st_registration_slots` and physical `id` versus logical
`identity` for each object. The fixed `registry_lifecycle` fixture restores its
owner's objects, registry and RNG after testing startup/new-room/tail aliases,
serialization, malformed metadata, and legacy mode.

New exact-target saves use version 13, appending a 265-byte `STO1` block:
magic (4 bytes), mode (1), active count (BE16), retained length (BE16), then
256 ID bytes with zero padding. Mode 0 stores original registration semantics;
mode 1 records explicit legacy array-order compatibility with zero count/length.
The new extension is preflighted before live-state mutation. This is not a claim
that the pre-existing base save reader is transactional for all malformed input.

Genuine version-12 ST saves remain loadable. They never stored registration
history, so that history cannot be reconstructed reliably: loaded sessions retain
the previous array-order behavior, including after a version-13 upgrade and room
changes. Confirmed restart initializes the reconstructed lifecycle. Ordinary
AGI V2/V3 saves remain version 11; other V1 saves remain version 12. Slot zero
continues to use the shared CE autosave policy.

Evidence: 2,304 original-versus-compiled pre-motion cases; controlled lifecycle
and alias replay; original live startup/intro/restart; actual original low-level
save/restore of count and all eight slots; native cold restores of versions 12
and 13; 271 memory and seven disk malformed-extension rejections. Original
allocation/position/graphics helpers are stubbed in component probes. Full
per-frame AI/cycle/VM ordering, previous-position publication and duplicate sprite
background ownership remain unqualified; this is bounded F27 qualification.


## Atari ST relocation search (F28)

`agi_atarist_fix_position_differential.py` compares actual original `$27c8`
with production `fixPosition`. Original `$293c` validity, `$1d62` registered
collision and `$1c10` priority all execute without helper stubs. The PRG identity
is checked before execution; return-PC/instruction-budget and response-count
checks reject incomplete runs. A scene guard requires the drawn peer to cause
relocation. The first original capture accidentally used update bit 16 for drawn
bit 1; it is marked INVALID and excluded from qualification.

The original first tests the supplied position. If it fails for the ego pointer,
it probes original-X minus width (negative becomes 1), then original-X plus width
(values above 159 become 159-width). Each probe uses short-circuit validity,
collision and priority tests. If both fail, spiral search starts at the right
probe. NPCs search from the supplied position. There is no initial horizon+1
clamp. CE's inherited clamp and missing ego probes are F28.

The fixed matrix has 1,440 cases: ego/NPC, widths 1/6/49, height 32, horizon 36,
fixed priority 4, selected coordinates around the horizon and picture boundaries,
and four scenes (clear, black rectangle, trigger rectangle, drawn registered
peer). It compares final coordinates and raw water/trigger variables. The fixture
backs up and restores all screen objects, both logical planes, registry and
variables. The pre-fix compiled executable has 572 mismatches; raw evidence and
executable hashes stay in the existing private reconstruction validation root.
All 1,440 cases pass after the correction. Fresh unskipped intro/hat/YM trace
and original beach target, bell/save-load, chapel paging/echo, CE keys/autosave/
slot-0/cold restores, DOS save compatibility, prior predicates/registration phase
and the 475 CxxTest + 4 CE + 62 Snatcher checks also pass.

This is bounded relocation qualification, not whole-loop motion or graphics
publication. Ignored horizon, automatic priority, other dimensions, signed-wrap
geometry, very long searches/byte leg-counter rollover, impossible-position
termination and caller scheduling remain separate. Original script/resources
and owner installations are unchanged.

## Safe geometry and authored room round trip (F41/F42)

The exact KQ2 ST target retains the original signed-word `checkPosition`
predicate. Original execution of 20 geometry cases establishes eight accepted
states whose subsequent priority lookup reads beyond logical row/priority arrays.
The native implementation rejects negative/off-screen baselines, nonpositive
widths and widened right edges beyond 160 before any priority/table lookup.
This is an intentional host safety boundary, not equivalence with unrelated
original memory contents. The original predicate itself is unchanged.

`agi_atarist_geometry_safety_oracle.py` records original predicate/read-address
evidence without helper stubs. `test_kq2_atarist_geometry_safety.py` compares the
compiled predicate and safe priority contract. All 20 fixed/automatic cases pass;
the valid eight-case baseline subset had five discrepancies. Canary allocations
contain all probed addresses. Unsafe automatic-table accesses and the original
small-canary wide-wrap cases were excluded from baseline execution.

`test_kq2_atarist_sprite_geometry.py` checks ten fixed direct-cel/list cases with
allocated padding around both logical planes. Before correction eight cases fail:
row aliasing, padding writes, and incorrectly admitted background rectangles.
The exact-target sprite list now admits only complete positive rectangles within
160x168 using widened arithmetic. Direct cel drawing clips each destination pixel
while consuming the complete source bitmap. All ten cases pass after correction.
These safety cases deliberately do not emulate unsafe historical rendering.
All 946 original on-screen cels still match (3,784 plane crops, 1,814,124 pixels).

Reproduce using the existing private game/original reports and a new artifacts
directory for each run. `agi_atarist_replay_predicates.py --original <capture> ...`
reuses validated original scalar captures, checks identity/counts and rejects
explicit invalid/incomplete markers. It does not regenerate original matrices.

`agi_atarist_original_restart.py --skip-intro --room-route` executes the protected
original disks through hidden Hatari IKBD input, including disk swapping. It waits
for drawn ego and completed room initialization, then records beach1 -> forest2
-> beach1. `test_kq2_atarist_room_route.py --original <summary.json>` executes the
same authored route in compiled CE. Settled room/previous room, baseline,
stopped direction, active count and retained slots agree: room2 has count1 and
slots[0,28]; return to room1 has count2 and the same retained slots. No scripts or
resources are substituted. VBL and host input timing differ, so x, elapsed time
and animation phase are explicitly excluded. The initial original probe that
sampled during loading is excluded. This is two actual room transitions, not
complete room/resource lifecycle qualification.

The F41 candidate is `c4d78e6fe39df88f6cea3b257afea5c89977f781871124ea35f77b97784d0b04`;
the F42 candidate is `40f8b94e4b74c59bfe3ac9e3533dec033e970d86cd9284bb9ee72d4e0959795e`.
Both are private validation copies from the authoritative working tree, which
also contains unrelated owner changes. Neither is an owner installation update.
Earlier sections retain their historical scope; the qualification/acceptance
ledgers record subsequent evidence and current remaining work.

The subsequent read-only diagnostic candidate
`d50f4abd6aa7e738729558e62b643155254fdc362992614d3af945942883f0a0`
adds `st_loaded_views` to native inspection. Original paused RAM reads record
pointer presence and active logic IDs in bounded chunks. Actual room2 has views
`[0,2,3,65,98]` and logics `[0,2,153,151]`; return to room1 has views
`[0,1,65,97,98,104]` and logics `[0,1,152,101]`. Compiled CE matches both.
These are cache/list identities, not allocator-address equivalence.

Add `--north-boundary` to the original room-route command to stage at x128 and
test the authored northern beach limit. Both original and compiled CE remain in
room1 at `(128,37)`, direction1, during continued northward input; the tool then
executes the ordinary east/west round trip. Earlier probes incorrectly expected
a northward room transition or staged through blocked scene geometry; those are
excluded fixture attempts, not production defects. The full regression results
above belong to the F42 executable; this later executable adds only read-only
diagnostics and has fresh resource-list and authored-boundary comparisons.

## Active-prefix restore and authored movement replay (F43)

`agi_atarist_original_save_lifecycle.py` shares the hidden original startup
session, creates read-only private game copies and a disposable native save
image, and executes original F3/a save, room2 displacement, F5/a restore to
beach `(100,100)`, then movement into room2 again. It executes actual original
UI, serializer, disk I/O, metadata/resource reconstruction and authored scripts.
There are no interpreter/resource/RAM substitutions. The source disks, private
game copies and source save remain unchanged by restore.

Original disk initialization is excluded: its `init disk` formatting failed in
this emulator setup. The fixture supplies native slot-header magic `123403` at
the original two-track slot boundaries. Unused header byte13 is nonzero because
Hatari otherwise discards a raw image on ejection. This does not replace any
original save payload or establish formatter equivalence. Failed setup/format
probes remain private and excluded.

`test_kq2_atarist_room_persistence.py --original <summary.json>` performs the
same functional sequence with compiled CE, including a fresh process before
restore and a displaced world before loading. The baseline diagnostic executable
loads stale inactive intro view55 in addition to the original saved view set.
Original `$51d4..$5208` rebuilds metadata through the saved ordered active prefix;
CE formerly fixed every host table slot. The exact-target correction follows
that prefix, including aliases, and clears unused host metadata pointers.
Explicit legacy array-order saves and other AGI retain their existing behavior.

Candidate `52a1d8b7c28cb1e48ca9ba97eacf8557a1ad744049f81498b6c0f4309d2885c4`
matches original pose, previous position, header-derived timing, registration,
loaded-view sets and logic order, then subsequent authored room movement. Both
source saves are unchanged by loading. Forest x/time/animation phase remain
excluded because input transports differ. This is a stopped-ego beach save;
moving-save states and cold original boot are separate coverage boundaries.
Fresh formats12–15/legacy-mode regressions, native save/chooser/slot protection,
intro/YM, bell/save-load, chapel text, DOS11, predicate/relocation/scheduler/sprite
checks and475 CxxTest+4 CE+62 Snatcher pass on this candidate.

## Final WP2 integration and restore context (F44)

Candidate `68fd2dcab4ee8a26399ba0cd5423da4f904c7b94a2d764f989420031a4a3ab74`
adds the original successful-restore exclusive-selection reset. Original `$52ec`
clears `$9120`, outside the serialized globals. The four-state instruction probe
in `agi_atarist_restore_context_oracle.py` and the actual original saved global
logic ID102 supply independent expectations. A valid owned native-slot2 selector1
previously survived restore and executed logic1. The exact-target loader now
clears selection while still consuming and validating the unchanged format field.

`agi_atarist_frames_differential.py --scheduler` now accepts three separate finite
matrices: `--control-scenes` (128 cases/1024 frames), `--dispatch-contexts`
(80/640), and `--varying-shapes` (16/128). They execute the real original scheduler,
motion, animation and graphics without helper stubs and compare compiled state,
RNG and both complete logical planes. All pass. Terrain includes land/water,
trigger, conditional/black barriers, ignore-blocks, automatic priority and15.
Dispatch includes two persistent scripts, global and exclusive0/1 contexts.
Shapes cycle through1x1,6x32,49x75 with separate16KiB original reservations;
an earlier undersized-reservation attempt is excluded. The original table at
`$8eea` has no V1 script priority-band setter; later-AGI custom bands are inapplicable.

The F43 stopped-save boundary is extended by an actual fresh-original-process
restore using `agi_atarist_original_save_lifecycle.py --save-image <private.st>`.
`--moving-save` instead creates and restores a moving ego, waits for original
disk/resource completion, checks resumed motion/history/latches, stops it and
continues into room2. Both original scenarios pass. The compiled counterpart
automatically reads the original report's moving flag and uses a fresh process;
`--context-original <restore-context-original.json>` also checks selector reset.
Moving x is measured relative to each backend's actual serialized x; transport
timing, forest x/time/animation phase and other room histories are excluded.
Original initialization/formatting remains excluded. These suites do not qualify
every save error path or a complete game playthrough.

## Complete VM programs and bounded control aliases (F45)

`agi_atarist_program_differential.py` executes fourteen fixed complete programs
through original `$564c/$4c` and compiled `runLogic`, comparing all normalized
variable bytes and returned PC. The1694-case suite includes executed IF/OR/NOT
bodies, up-to255 bounded loop iterations, early return, no-op52 and signed
32767/-32768 jumps. No original helper is stubbed. The first1331-case native
comparison passes968 branch/control cases but fails363 cases: raw v250/v252/v254
write independent host bytes while original storage aliases player control,
input direction and block activation at `$857f/$8581/$8583`.

The exact-target numeric accessor and notification writer now address those
three fields directly. Player/block storage preserves full byte values instead
of collapsing noncanonical true values. Other AGI access behavior is unchanged.
Native15 retains its layout; saving materializes canonical alias bytes, loading
preserves coherent noncanonical block bytes, and older independent movement
booleans remain the fallback when the raw byte disagrees.

`agi_atarist_frames_differential.py --scheduler --notification-aliases` adds48
cases/384 complete frames with those notification targets, all four motion modes,
normal/end cycles and normal/aliased registration. Original state/RNG/two-plane
outputs match, including completion changing player control during scripts.
`test_kq2_atarist_variable_alias_saves.py` checks three coherent controlled native
snapshots through fresh-process load/re-save without overwriting the source.

`agi_atarist_sound_aliases.py` executes original sound0 start/natural completion
with a GIaccess register-file boundary, and production native SoundMgr start and
explicit completion callback. Three aliased destinations match. A pending sound
snapshot completes its notification coherently in native variables, controller
and block fields without changing the live pending state. Each native case uses
a fresh disposable process; audio stops and resources/gameplay state restore,
while stopped-driver diagnostic history is retained. A first temporary second
YM2149 instance was rejected by its singleton guard and is excluded. Callback
delivery here does not establish timer/PCM/replacement equivalence.

Final fixture candidate:
`92d478fa69b5e80e9d75031cc53269df35baa61f8575c54b268980dc8734bfa4`.
Full intro/YM, bell/save-load2.942253s, chapel, native12–15 compatibility,
movement/registry guards, moving cold restore, CE shortcuts/autosave and DOS11
receipts belong to production-identical earlier build
`b23923269e9128aeedc9372ce552766638d417322bd834bc0b511ce7c288518b`.
The later build adds only the sound fixture. Each receipt retains its own hash;
private `wp4-alias-provenance.json` records the association. These are bounded
VM contracts; remaining load/call/resource semantics and interpreter-wide
qualification are still open. No arbitrary historical memory overlap is claimed.

## WP3 parser acceptance and original normal-editor capacity (F46)

`AGI-ATARIST-WP3-ACCEPTANCE.json` reconciles dictionary lookup, normalization,
ignored/significant words, unknown-command acceptance, said, preserved spelling,
empty/malformed/overcapacity input and actual authored prompt recovery. Original
corpora are reused:2489 parser inputs,3342 preserved-text inputs and11700 said
outcomes (300 fixtures x39). Thirteen new length cases extend coverage through79
bytes; no completed original bulk matrix is regenerated.

F46 corrects a demonstrated normal-prompt limit. Original `$6b06` compares the
input count with `$4f`; `agi_atarist_editor_oracle.py` executes actual `$6a7c`
editor, Return, copy and `$4362` parser for lengths0/37/38/45/79/85, retaining
0/37/38/45/79/79. Only `$570a` character/display output is intercepted. The normal
protected game independently accepts45 characters and recovers after rejection;
CE before truncates that input to37. Exact ST now accepts79 with82-byte prompt
and history buffers, reserves enough physical console rows, and emits the unknown
word as the original character stream before40-column wrapping. Other editions
retain their prior input limits and optional command-window behavior.

`agi_atarist_original_parser_lifecycle.py` uses original IKBD/input/parser/scripts
and console for valid input, unknown suffix, punctuation rejection, valid recovery,
empty input,45-character unknown input and recovery. Its sources are protected.
`test_kq2_atarist_parser.py --original-lifecycle <summary.json>` compares actual
responses and settled raw v9/v11. Add `--original-editor <wp3-editor-original.json>`
to check native85-to79 truncation and another recovery using the independent CPU
expectation. Nine native phases pass, without extra acknowledgement. Pending long
prompt and resulting response screenshots show all text/cursor rows contained.

Full-system85-character attempts did not reliably settle/submit and mixed the
following command; both are INCOMPLETE/excluded and their cause is not established.
They do not establish full-system79/85 equivalence. Earlier console normalization
also retained a wrapped cursor echo and inserted whitespace inside the token;
that comparison is excluded. Corrected normalization derives unknown text from
the raw response and removes console-inserted newlines inside its token. This is
response-text equivalence, not pixel equality or physical keyboard cadence.

Candidate `fcd5824fad1ae89afd20ce85fa9b87f610871f18a0d41a9f3a4cbd2f7cbae350`
passes all above, full intro/YM, bell/save-load2.940871s, chapel paging/echo,
native12–15 compatibility/guards, moving cold restore, CE shortcuts/autosave,
modern slot protection, DOS11 and475 CxxTest(debug/release)+4 CE+62 Snatcher.
Private `wp3-final-provenance.json` records actual receipts/source state. Core
WP3 is qualified; input/controller cadence, alternate editing UI and general
text/font/raster qualification remain their packages. Parent34 stays open and
detection remains experimental; owner installations are unchanged.

## Same-frame scheduler reentry (F47)

Original `$38b8..38d2` clears entered word count v9 on schedule restart while
retaining controllers and prior border bytes until the next outer input boundary.
Inherited CE reset did the reverse for those observations. The exact ST reset
now follows the original; other editions retain their existing reset path.

`agi_atarist_frames_differential.py --scheduler --reentry-contexts` runs36 fixed
one-frame cases: call, persistent load and global load, normal/aliased registration,
word counts0/2/5 and controller false/true. Callee copies preserve observations
before actual original `$37fc..3810` input preparation. Original `$3b24` alone is
stubbed to bind fixed synthetic logic253/254; native resources are preloaded.
This establishes scheduler behavior, not resource I/O or decoding. Explicit CPU
stop hooks delimit both phases; earlier exception captures are incomplete/excluded.

Before executable `08b17116cf84191b623d681d2907f65e87c817f4b9e5ea0066e897bfb79f3030`
fails12 call cases;24 other contexts pass. Corrected executable
`816b9702401a566aafa95c624915792ab63c8ae700854de843205d0e7eb0f924`
passes all36, including state/RNG/logical planes and scheduler metadata. Same-hash
intro/YM,bell/save-load,parser79,console,CE keys/autosave/choosers,cold restores,
native12-15 registry/movement compatibility and DOS11 pass;475 CxxTest in debug
and release,4 CE and62 Snatcher checks pass. Private `wp4-reentry-provenance.json`
records receipts. WP4 remains open for remaining VM/resource contracts.

## Sound replacement completion notification (F48)

Original `$6652` replaces the pending variable directly. Explicit `$6770` stop
sets the current completion variable; replacement never signals the old one.
`agi_atarist_sound_sequences.py` executes both paths and real original natural
completion for fixed sound0->sound1, different variables20/21 and the same20.
Only GIaccess is a register-file boundary. Native fixture uses the current
SoundMgr and explicitly delivers completion, with a fresh process per case.

Before `533a9093d8fde2c7e71a416fe6e133bddbc70a0ca5a60b2f0cd63accfc111846`
fails different-variable replacement by setting old20=1 early; stop and same20
match. Exact ST now discards only the old pending selector on replacement;
explicit stop and other AGI behavior retain prior notification semantics.
Corrected `3f545bc57b0bffbe6b2dfe74543de9131dee3f8e2f39b0862233afefe444be60`
passes all3; aliased sound notifications/native snapshot saves, full intro/YM,
bell/save-load2.933169s,CE shortcuts/autosave/cold restores,DOS11 and475 CxxTest
in debug/release+4 CE+62 Snatcher pass. Initial bell save-window timeout is retained
incomplete; isolated same-hash recheck passes. Its initial cause is not established.
Private `sound-sequence-provenance.json` records receipts. These fixed pre-tick
replacement sequences exclude warm/midstream driver register/mute/PCM/host cadence.

## Complete readable raw-resource corpus (F49)

`agi_atarist_resource_oracle.py` executes original `$61dc` packed directory decode,
`$5a4c` resource header/length/sector assembly, `$3c82` allocation and `$3e76`
copies. Only floppy wrapper `$1762` supplies immutable raw sectors. Protection is
initialized successful and current volume preselected; physical controller,
copy-protection, disk-swap prompts and error UI are excluded. Known dangling
logic98 is excluded; initial iteration reaching it produced no completed capture
and is marked incomplete. All123 readable logics,101 pictures,186 views and27
sounds match independently extracted resource bytes:437 bodies/434204 bytes,
1166 sector reads,91 track/head-crossing resources and66 multi-sector reads.

`agi_atarist_resource_differential.py --original <original.json>` compares every
returned byte hash with actual native directory construction/image loader output.
The resource_body fixture uses a local directory copy and changes no live decoded
cache or directory metadata. Candidate
`fadc8da08e136d627d4fb050540ff8e40c85f348010c19b205abab5a92aeb40f`
passes all437, plus same-hash sound replacement3 and CE saves/cold restores.
No production loader change was required. This later build adds only the resource
fixture; F48 full native/DOS/broad receipts retain their preceding executable
identity. Private `resource-body-provenance.json` associates source/receipts.
Decoded metadata/message/cache ownership and missing/corrupt-resource handling
remain separate WP4/WP8 contracts; WP8 is not complete.

## Normal input-service queue ordering (F50)

Original `$69de` consumes all queued direction/controller records before returning
to the script loop. `agi_atarist_input_drain.py` executes actual `$25dc` queue,
`$3660` raw keyboard translation and `$2bd4` controller dispatch with only TOS
console BIOS `$3e96` supplied fixed key records. All192 original results also
match after relocation to observed base `$1b018`. Eight empty/single/multiple/
repeated direction and controller4/6/8 sequences cover enabled/disabled input,
initial input0/7, prior key0/3/7 and player/program control.

Before candidate `2181c580255a8185417d789f0ea4956bb0e2f47da3a2af708051f91a3b14e2f6`
fails72 enabled multi-event cases: one event is handled and the rest remain
queued, so scripts can observe partial direction/controller state. Empty/single
and disabled contexts already match. Exact ST normal service now drains its
already-polled finite queue; input disable, active dialogs, quit/restart and
other editions retain their boundaries. Corrected
`e5091f99a3aa47214665b79e7d2a5b0e2e09416af0a9ad3c6befa1228b1ebd5b`
passes192/192. This comparison excludes text/Enter, UI builtin controllers13..19,
physical event arrival cadence, joystick hardware and full input/VM frame traces.
Native parser79, chapel paging/full echo, CE shortcuts/autosave/cold saves,
modern chooser, DOS11, bell/save-load2.927286s and475 CxxTest debug/release+4 CE+
62 Snatcher pass. Full unskipped intro/hat/original YM register trace also passes. Private
`input-drain-provenance.json` records exact receipts. WP6 remains open.

## Full readable logic load/decode and native cache/reload (F51)

`agi_atarist_logic_loader_oracle.py --raw-original <F49-original.json>` extends
original execution through `$3b24/$627e/$59e2/$5a4c` and actual `$4bca` metadata /
`$214e` message decryption. No resource/metadata/decryption helper is stubbed.
The same `$1762` immutable-sector hardware boundary, initialized protection and
selected volume exclusions apply. All123 readable logics execute, dangling98
excluded. Full decoded bodies, code/message pointer layout, bytecode length and
message count are captured independently of CE.

`agi_atarist_logic_loader_differential.py --original <original.json>` compares
actual production loadResource/decodeLogic against those bytes/counts/lengths.
Its backed logic_decode fixture runs fresh load, cached load after changing cIP,
actual unload and fresh reload. All369 phase results match,113475 bytes per corpus;
cached cIP resets to2, cached bytes are not decrypted twice, and unload clears
owned data/text pointers,loaded flag and message count for all123. Recorded room,
logic IDs,loaded views and registration slots are restored before/after the suite.
Original arena allocation and native keyed cache allocation are different host
strategies; this does not qualify cross-resource eviction or room-reset scheduling.

Candidate `4bff360a3d4629470e3fc88bc41c3787e03240e41d57cb18dfd217c30926686b`
passes all123/369 plus same-hash192 input service and CE shortcuts/autosave/cold
restores. No production decoder change was required. F50 full intro/parser/UI/
DOS/broad receipts keep their own preceding executable hash; this build adds only
the decoder fixture. Private `logic-decode-provenance.json` records association.
Remaining command-loading/scheduler integration, errors and platform boundaries
stay explicit WP4/WP8 work, not implied by this component corpus.

## Actual VM loading, safe resource failure and WP8 acceptance (F52�F54)

`agi_atarist_logic_load_programs.py` compares seven fixed complete VM programs
through actual original `$564c`, persistent/global/call dispatcher and full disk
loader/decryption. Only `$1762` supplies immutable sectors. Each program selects
one appropriate physical image; no swap UI or resource helper is stubbed. Original
ordered duplicate loads, first-global retention, exclusive index/new-room byte13,
post-call trailing-assignment suppression and loaded decoded-body hashes all match
compiled runLogic/loadResource/decode. Original addresses/free-memory notifications
and native keyed-cache allocation are explicit host differences. Loaded authored
callee bodies are not executed by this component matrix; F47 and actual authored
intro/room/restore continuations retain their separate scope.

`agi_atarist_resource_error.py` executes the supplied dangling logic98 entry:
original low-level `$5a4c` returns0/error2 with arena rollback. Native returns
logic_resource_load_failed, preserves recorded context and permits save/load.
This safe host rejection replaces original outer physical retry/prompt UI; it is
not UI equality and repairs no game data. Native init.disk is likewise an explicit
filesystem adaptation: original `$03cc/$3246..33b8` formats26 tracks/two heads and
writes123403 slot headers; native portable saves create owned slot files directly,
so the command is intentionally a no-op. Physical formatter execution is excluded.

`agi_atarist_inventory_loader.py` executes original `$2fde` inventory initialization,
actual resource reading,allocation,offset/location expansion and name copying;
only the same sector boundary is supplied. All85 initial slots match actual native
startup names/locations. This resolves resource-data acceptance, not inventory UI
selection/raster or altered unused-name pointer artifacts.

`AGI-ATARIST-WP8-ACCEPTANCE.json` reconciles16 rows: valid directory/data/decoding,
resource commands/cache,known error,native12�15 persistence/guards,control and sound
snapshots,actual original stopped/moving saves and fresh-process native restore /
continuation,slot policy,choosers,restart/native lifecycle and preservation.
Integration candidate
`424777f4a875733c741cf2bb30ab1a6441e5b3ed2dc6f569507be7397187fa67`
passes raw437/434204 bytes,decoded123/369 phases,resource-program7,error continuation,
registration/genuine12/native15+271memory/7disk guards,movement/genuine13/14+
22memory/11disk guards,stopped/moving cold restore,three alias and pending-sound
snapshots,CE shortcuts/autosave/slot0/modern chooser,full intro/hat/YM,bell/save-load
2.932145s,DOS11 and475 CxxTest debug/release+4 CE+62 Snatcher. Original disk hashes
remain unchanged. Generated original-save headers and asynchronous moving replay
boundaries stay explicit; original save import and physical disk formatting are
not native requirements.

Later candidate `5df9006713e1bc79df1d10a75f8c0e8c9491a4b23dfd22748589b86ffbc59cb4`
adds only read-only inventory_data;85/85 inventory,native save/cold restore and
known-error continuation pass on that exact hash. Earlier integration receipts
keep424777 identity. Private `wp8-final-provenance.json` associates receipts.
WP8 is qualified; parent34/final acceptance,remaining VM/graphics/UI/timing and
integrated packages continue. Detection experimental; owner installations unchanged.


## F55/F56 static picture composition qualification

`agi_atarist_add_to_pic.py` executes original VM564c, command098a,
temporary setup10b8, placement27c8 and static draw/control box1cca,
with real sixteen-color dispatch and no helper stubs. Four actual resource cels
(21/0/124/55; 4x4,6x32,49x22,20x75) cover automatic/fixed14 priority,
background priorities4/10, left/right-fitting placement and one/two calls.
Reuse --reuse-original for compiled comparisons; --extend-from reused the
first16 original captures when expanding to64. Corrected isolated baseline
`a25fd27dbec8ef00a9d9219d403de0b56739e1bdc704cc0d92b9077469ce85a0`
fails64/64; candidate
`4291045f8ee4a22297bca0be1689b84a4319525c72ef1b156741654d35c5f58a`
passes64/64 exact planes, temporary position/priority and recorded-call counts.
Exact-edition fixes use control border0 and ordinary requested-priority placement
checks. The first compiled fixture retained ego and is excluded. A preliminary
DBRA row-wrap inference was incorrect and explicitly rejected; no special box
kernel was added. Supplied scripts contain10 static sites; static presence alone
does not prove runtime reachability.

`agi_atarist_frames_differential.py --scheduler --static-pictures` adds two static
commands amid32 scenarios/256 complete frames with active/inactive ego,
normal/wander movement, forward/reverse cycles and four registration sequences.
The unseeded original comparison has16 active-ego failures and is retained.
`agi_atarist_static_identity.py` independently proves that original10b8 leaves
temporary identity word+2 uninitialized while collision1da6 reads it: memory
hooks observe no helper writes; controlled0/1/65535 seeds change the results.
CE already uses distinct temporary identity-1. With explicit original
--static-identity 65535, all32 scenarios/256 frames match state,RNG and both
planes. This is a deterministic safe host contract, not equality to arbitrary
historical caller memory. Identity is an explicit controlled input; there are no
helper stubs. No further caller-memory permutation search is required.
Actual resource dimensions are covered separately by F55.

Same-candidate introduction/hat/YM, bell/save-load (2.934665s), parser, chapel
console, native shortcuts/autosave/slot0/cold restore, modern chooser and DOS
movement/save/load/format11 pass. Broad475 CxxTest debug/release,4 CE and62
Snatcher checks pass. WP5 acceptance and remaining interpreter packages continue.
Evidence/resources remain private; detection experimental and owner paths unchanged.


WP5 recorded-call reconstruction is also qualified: add-to-pic runner
--replay-recorded --reuse-original reuses all64 original plane expectations,
erases the native rendered background and replays the actual recorded calls
through replayImageStackCall, the native restore dispatcher. All64 pass on
`629ae09000ce2dd19ca8924195c9c357a10f1e0e4793c2a0f039160ae29faa1a`.
Same-hash native shortcuts/autosave/slot0/saves/cold restores pass. This fixture
adds no production behavior and does not relabel preceding production regressions.
Full save byte-stream/lifecycle qualification remains WP8 evidence; this check
specifically closes the static recorded-call redraw gap.
AGI-ATARIST-WP5-ACCEPTANCE.json reconciles14 finite rows. WP5 graphics is qualified;
WP6 text/UI,WP7 timing/sound and remaining VM/integrated packages continue.


## F57/F58 warm sound and built-in input

`agi_atarist_sound_warm.py` compares18 actual original warm sequences:
0->1,1->0,30->0 after2/17 driver ticks, uninterrupted replacement,second-stream
mute ticks4..8 and explicit stop17. Only GIaccess is supplied as a register-file
hardware boundary. The local compiled shared AtariSTSoundDriver records absolute
manual ticks across start resets, without creating a second YM output singleton.
All traces,final registers and silence ticks match on
0184c9b40ae13076d6a07e11e9080f64fb41e3f3b4f0d72de2ba87ac049b8b16
and on corrected79658... below. No production driver correction was needed.
SoundMgr notification semantics remain separately qualified byF48; this suite
makes no PCM or host timer/pause claim. Reuse --reuse-original for rechecks.

`agi_atarist_builtin_sound.py` executes original2bd4/2c54..2cca/6c2a/4c52/6770,
with only570a character sink. Four initial enabled/playing combinations through
pressed/held/absent/pressed services establish toggle,repeat latch,consumed
controller,message and active-stop completion. Normal compiled F1 previously
left sound enabled with no message on0184c9b40ae13076d6a07e11e9080f64fb41e3f3b4f0d72de2ba87ac049b8b16.
Exact-target postqueue service now implements that functional contract; F1 and
Ctrl-S use their existing controller17 bindings. Other editions retain prior input.
Candidate79658aeab39532da8a1b4fa7acb70122831e09ca4a88426a7fb8b28dcfd5ddbc
passes silent toggles and actual authored bell active-off/muted-active-on tests.
Use --bell-save with a private native bell save, --reuse-original, --exe/--game/
--extra/--artifacts. The harness initializes an owned native root,closes it,copies
the save and reopens it before save-manager inventory; source save is preserved.
Initial late-copy/unowned-root attempts are excluded. Initial transient22 assertion
also excluded: the authored script consumed completion and started its next muted
strike before inspection; reset driver generation proves that normal reaction.
The accepted harness permits direct stopped/completed state or that next-strike
reaction. Enabling a muted active sound preserves pending22 and its generation.
Physical repeat cadence and console raster equality are not claimed.

Same79658... full intro/hat/YM, bell/save-load2.93840878s,192queued-input,18warm,
3SoundMgr stop/replacement notifications,parser,chapel text,CE shortcuts/autosave/
slot0/cold saves,modern chooser,DOS11 and475debug/release+4CE+62Snatcher PASS.
Remaining UI/controller/pause/timing scope continues; WP2/WP3/WP5/WP8 completed.


## F59/F60 prompt controls and pause

`agi_atarist_prompt_builtins.py` executes original2bd4/6b62/6b94/6c08/6c2a
with only570a character sink:8 cases,32 controller-service boundaries. Cancel
clears the partial line; recall appends the previous suffix from current length
instead of replacing it (xy + previous look tree -> xyok tree). Native normal
Ctrl-C/Ctrl-E/authored-parser responses fail6/8 on79658...; corrected prompt-only
2b6df44624bdd5a410d7747cfe790357241d95e21fd76b9c2c34c674f5de2c16
and combined candidate below pass8/8. Controller flags stay script-visible;
independent repeat latches and recall-before-cancel order match original dispatch.
F2 remains the owner-requested recall binding. This is functional buffer behavior,
not pixel/character-sink equivalence or physical repeat timing.

`agi_atarist_pause.py` executes original2bd4/25b6/34f6/3640/2738/26ea/25dc/3660;
only3e96 console BIOS supplies raw keys. Six initial paths are reused with
--extend-from for four controller-key paths,not regenerated. Ordinary text,Enter,
Escape and equals-as-Enter resume; directions,function keys and other controller
bindings do not. Native baseline79658... Escape fails to pause (300ms cycles10->15).
The first pause candidate fixes six classes butCtrlC still resumes; that retained
7case/1failure receipt motivated the final control-key filter. Combined candidate
87b93c8feb20d0933dbd4c62b8e8bf839b85c63c7627876932f5d14770f5522d
passes10/10 steady-clock pause/resume paths with >=3 timer callbacks per300ms hold,
unchanged script cycle count,ignored-key/sound stability and subsequent script
progress. The native pause uses the normal key wait without PauseToken,so audio/
timer continues while scripts stop. Original CPU capture establishes control flow,
not interrupt timing; native normalized input/layout and unsupported character
handling remain host boundaries. No universal raw-key or cycle-perfect claim.

Same combined candidate passes prompt8,input192,F58 active/muted bell controls,
parser,chapel,CE keys/autosave/slot0/cold saves,modern chooser,DOS11,bell/save-load
2.93515258s and475debug/release+4CE+62Snatcher. Full unskipped intro/hat/YM also PASS on this exact hash.


## F61/F62 custom prompt and keyboard mode

`agi_atarist_custom_prompt.py` executes original controller19/2cda/2af8/2362/
4c52/cursor routines;2738 supplies logical dialog keys and570a is the character
sink. Six cases establish empty/normal prompt,29-character capacity (30 includes
NUL),35-character truncation,backspace and unchanged-on-Escape. Adjacent256 raw
variables remain unchanged. Native Ctrl-P previously opened no dialog. Native
string editing now matches all6 through actual key events; console drawing,
command echo and row reservation use the runtime prefix plus space.
--lifecycle-only verifies that warm restore retains the current preference while
a new process defaults to > and does not import the saved session's prefix.
Original8467 is outside saved game payload; this is distinct from raw253 below.
Native sequential cancellation preserves currentAC rather than resetting to the
independently initialized original >; the unchanged-value relation is explicit.
Prefix-only1f54720a852cd52b12d798ee37b018bdff05de321692c5a046dcfc4cb71a7751
passes6 and lifecycle; final combined candidate below also passes both.

`agi_atarist_keyboard_mode.py` executes original69de/25dc/3660/373c/2bd4/2d1c/
4c52 with only console BIOS and570a sinks. Sixteen cases cover canonical initial
mode0/1,toggle0/1,digits8/5,lettera andUp. Raw8582 is numeric variable253;
controller18 XOR1 must operate on that byte,not a separate Boolean. Normal8
changes both direction latches to1; baseline1f547... remains0/0. Missing new
read-only mode/text diagnostics in that baseline are not counted as defect proof.
Corrected postqueue Ctrl-T toggles raw253,prints its state,and uses an independent
repeat latch. Normal numeric directions feed the previously qualified latch path;
0/5 are consumed without direction change (original sentinel9 discards them).
Nonzero debug mode permits numeric command text. Native normalized navigation/
numpad diagonal mappings remain framework input adaptations; native modal string
editing accepts logical text/numeric input. This is not raw TOS keyboard-layout
or noncanonical-byte permutation qualification. Raw253 remains part of native
variable/save representation; custom prefix does not.

Combined candidate
`a2dea2ed809b906439312cd5076b9078062626b3425a846742c6af20ff4c77fd`
passes mode16,prefix6+warm/cold preference,prompt8,pause10,input192,F58 active/
muted bell controls,parser,chapel,CE keys/autosave/slot0/coldsaves,modern chooser,
DOS11,full unskipped intro/hat/YM,bell/save-load2.93426047s and475debug/release+
4CE+62Snatcher. Inventory/status/UI reconciliation continues; WP6 remains open.


## F63 inventory/status functional qualification

`agi_atarist_inventory_ui.py` executes original67a4 content/formatting/249-owned
iteration and25dc/3660 translated modal wait. Twelve cases use a fixed three-entry
decoded table,empty or two owned entries,score0/17,max185 and Tab alone or Enter/
F1 thenTab. Display backup/restore1bc0/1bb8,color599a,cursor58ba,character570a and
console BIOS boundaries are explicit; no original raster equality is claimed.
The original displays score/max/title/items and returns only for Tab.

Nativea2de... baseline screenshots show absent score/max and invisible heading;
Enter incorrectly returns (cycles5/4->8/8),while Tab cannot return (5/4 unchanged).
Exact-target status now supplies explicit color9 rather than a nonexistent opcode
operand to text.screen. It draws the original information/positions and uses a
Tab-only inventory innerloop without later item-selection semantics. Display
pixels and prior graphics/text mode are backed/restored; generic editions retain
their previous path and TTS remains available. Overfull synthetic lists clip before
reserved row24 instead of drawing offscreen. Separate text.screen/graphics command
lifecycle remains subsequent qualification scope.

Native candidate
`47de641a85a1468c4d914a66a5352fad2d1d97572dcd67e8acfe92592b95f32a`
passes actual empty and owned UI phases. Authored debug commands acquire real
Sword/Trident and set score17; names are independently compared withF54original
inventory resource data. Read-only diagnostics describe the actual drawn array;
reviewed screenshots show visible score17,max185,heading,two items,Tab instruction
and the restored forest scene. Enter/F1 retain the modal screen,Tab returns,
locations/score stay unchanged and save/load guards are false while it is open.
No arbitrary game-state setter or source-resource edit is used.

Same47de... fullintro/hat/YM,bell/save2.93301426s,parser,chapel,CEkeys/autosave/
slot0/coldsaves,modern chooser,DOS11 and475debug/release+4CE+62Snatcher PASS.
Prior input/editor/kernel receipts keep their preceding exact hashes. The added
custom-prompt runner --lifecycle-only --keyboard-lifecycle also confirms on a2de...
that saved raw253 mode restores in warm/cold processes,while current-session
prompt remains outside the saved payload. These two kinds of state stay distinct.


## F64 object preview qualification

Candidate SHA256 adcc2f34d4eecea27271a8d5d0f5284a712abc6b2eea54f240390991716f70d9.
Original36 actual resources referenced by38 static sites execute640e, real blitter,
heap,metadata,save/restore and formatter. Explicit570a character sink/3e96 console
source do not establish physical console pagination. Cached oracle does not claim
original cache-miss disk I/O; cleanup ownership established at6628..663c.
Compiled72fresh/cached cases PASS full visual/priority planes,temp geometry,text,
restored planes and cache ownership. Actual authored get object50/look sword
(view142) PASS1500fixed panel pixels,Enter return,newly loaded view released;
visible description/footer screenshot reviewed. Baseline47de had1486/1500 panel
mismatches and leaked newly loaded view. First candidate36fresh-only restoration
failures traced to native unload rebuilding sprites; unload now precedes restore.
Same candidate chapel pagination/echo,native keys/autosave/slot0/cold restore,DOS
format11 and475CxxTest debug/release+4CE+62Snatcher PASS. No owner install changes.
Reproduce with devtools/ce/agi_atarist_show_object.py --interpreter PRG --game GAME
--audit AUDIT --exe CANDIDATE --extra ENGINE_DATA --reuse-original ORIGINAL_JSON
--artifacts NEW_DIRECTORY; add --live-ui for authored integration.
Original raw evidence,planes,text and screenshots remain private.

Next text-mode investigation:1bc0 calls185a which clears physical framebuffer;
1bb8 calls185a then1ba0 copies logical background to physical display. Reject
prior persistent physical backup hypothesis. Execute original transitions before
changing production behavior. F63 display helpers were explicit boundaries and
its contents/Tab evidence did not establish original physical restoration.


## F65 text-mode cursor and original-system UI checkpoint

Candidate17157703a4ce26b3be4f1fa55dab119e8dd1170df9f71631ee906c0fdbcbf3cb
passes3text-mode transition comparisons after all3baseline failures on
ca3899c00738fdf52811218795bb37f5ea3cc82a9b87ba50fdf97ade510f19f7.
Original6executions covertext/graphics/clear inbothdisplay configurations with
patterned physical frame/distinctlogicalbackground andnonzero6,7cursor. Only
TOS3e96 is supplied. Native actual mapped handlers already matchedall25rowcolor
histograms andlogicalplanes;onlycursorneeded0,0or21,0 reset. No persistentphysical
backup correction. Same1715 nativeinventory/Tab/content,fullintro/YM,DOS11 and
475CxxTest debug/release+4CE+62Snatcher PASS. Text-mode tool reproduction:
agi_atarist_text_mode.py --interpreter PRG --game GAME --exe CANDIDATE --extra DATA
--reuse-original ORIGINAL_JSON --artifacts NEW_DIRECTORY.

Original-system UI tour original-ui-tour-console-settled is PASS,14phases,
writeprotectedSTX unchanged,actualIKBD/TOS,no helperstubs:authoredfasttalk+settled
forest transition,emptyinventory/Enterignored/Tabreturn,customRoyalprefix,
raw253debugkeyboard,numericgetobject50,Sword249,normalkeyboard,swordpreview,
oneReturnreleasesfreshview142,ownedinventory/Tabreturn. Consolemustsettlethree
unchanged60VBLintervals. Earliermissingdebugroute,wronglocal/globallogicassert,
loading-room predicate andpartiallyprintedUI captures areINCOMPLETE/superseded;
none establishes original UI failure or pagination difference.
Fixed-region original/native raster comparison viewer-fullsystem-raster PASS:
3000panel samples plus10240fullconsole pixels,zero differences against actual
nativeadcc2f34d4eecea27271a8d5d0f5284a712abc6b2eea54f240390991716f70d9
F64 screenshot. Fixedaspect/palette-index pixelcenters only,not wholeactors/RGB.
Original andnative actual settledviewer showalltext/footer andoneReturn.
Toolsoriginal_ui.py andui_raster.py preserve full raw evidence privately.
Five dispatch rows0e/4e/53/54/55 reconciled withexplicitbounded scope;remaining
rows/packages continue. F66 investigation:all20actual positioned-title display
sites executeoriginalf4c/4bca/4c52 withcursor/colorpreserved. This callerusesprintf,
NOTordinaryprint's4aaa source-awarewrapper. Original-onlycapture display-original;
compiled positioned-display comparison stillpending. Do not infercorrection.


## F66 positioned-display qualification; joystick correction building

F66 no productiondisplay change:all20actualtitle97 display sites match actual
originalf4c/4bca/4c52 cursor/color andnativefullraster,1280000pixels. Finalfixture
candidatef264091a4adc47732667cbcf70a4996b7fb83a84d110b7626216df4ac18b8c74
backs/restores nonblockingnotification,TTScombinedtext/row andrenderoffset aswell
astext/logic/cache/display ownership. Initialfixturealso matchedraster butmissed
notificationrestoration;finalisolatedreceipt is qualification identity. Original
570acharactersink/3e96BIOS explicit;expectednativefont comes fromindependently
qualified747788...2048byteoptionalfont. Allactualtextsfitcolumns;noarbitraryunsafe
printf/control-string claim. Callerprintf4c52 isdistinctfromordinary4aaa wrapper.
Nativeproductionbehavior remainsF65;doNOTrelabel1715regressionsasf264tests.
Toolagi_atarist_display.py usescachedoriginalcapture plusactualcompiledfixture.

NextF67 joystick:actual3510 packet-to-eventqueue32cases cover16directionbitmaps
withfire0/1;XBIOSsendboundary anddevice-readyflag explicit. Firecontroller11
precedesabsolute direction;25dc260e..261a suppressesjoystickdirection while
keyboard8708nonzero. Native1715before ignoresall8nonneutralaxes(8/10failures).
Hostleftstick,Dpad,A-fire inputpath isbuilding. Nativeaxes/deadzone/devicefocus
arehostadapterstate,not originalsavepayload;keyboardhistorymustremainseparate.
No joystick equivalence claim untilcompiledcorrection/integration pass.


## F67 native joystick verified; text-color boundary baseline building

Candidateec19e8910faa36b64c8ca174edb80b5b82a5c0f63b4a4b8f449a15775b260b85
passes26axis/Dpad/neutral/keyboardpriority/hostdeadzone/focus cases andactivecentered
joystick queue-clearing/A-fire/heldA secondpause integration. Original32packet
and64service cases/192boundaries executeactual3510/25dc/69de,only3e96send/empty
keyboard and570acharactersink. Nativebefore1715 ignores8nonneutraldirections
(8/10fail),andvalidbuttonbaseline cannotresume pause. Initialwrong cycle-start
predicate excluded;built-inpause precedescycle publication,so stablecompleted
cycles establishit. OpposedhostDpadcontacts/release safelyreturn0,whereoriginal
impossible15 lookupaliasesmutablepacketbytes andproduces3968/lowbyte128. Old
immutable-table oracle assertionrejected usingcachedactualCPUoutput. Native
physicaldevice vectors/analogdeadzone areexplicit hostadapters,not hardware
replication. Keyboard8708 latchretained/prioritized;joystick usesabsolute direction.
Hostdevice stateoutsidepayload;CtrlJ obsoleteinstall replacedbyautomatic input.
Sameec19 passes192inputdrain,10pause,fullintro/YM,parser,chapel/completeecho,
CEkeys/autosave/slot0/coldrestore,DOS11 and475debug/release+4CE+62Snatcher.
Filesjoystick-original,joystick-service-original,joystick-axes-expanded,
joystick-button-before-valid,joystick-button-expanded,joystick-safe-opposites.
No owner installation/push/release;remaining packages continue. NumericEscape
stale-stack difference nowclassifiedIntentionalCE underexplicitowner safe-native
instruction(lines98/112),not pending anotherpermission orclaimedoriginalvalue.
Newcache reusepaths assertoriginalinterpreteridentity before stampingprovenance.

F68 next:original599a ORsf0 and599d0 returnslow4bits;inheritednativeattribute
storesrawforegroundbyte. Original/compilercolor boundaryneedsmeasuredbefore/after;
text_modefixture nowacceptsboundedbyteoperand andreportsactualglyphink. Baseline
buildactive(build-text-color-baseline.log);no productioncolor change yet.


## F68 color-operand boundary qualified; page-key correction next

Actualoriginal599a/59d0 all512cases(256bytes/bothdisplay configurations) establishes
low4bit selection. Native7cc16c3196e3d52882ce1e9c54ec15d7fa724482e7af575aa5eae70190e7504e
fails240/256:operand16 rendersglyphink16 instead oforiginal0. All256native
request/responses andterminalexit0 existed;aggregate-report variable-shadow
KeyError repairedbyrecoveringverifiedtranscript ratherthanrerunningnativecases.
Correctedcandidate18be35079d71a67a8e601ec80638327ffa165b3c5792c6f8c3d5e32e73e7d398
passes256/256actualselector/getter/glyphA tests. Exacttargetforegroundmaskonly;
all20title/1280000pixels,nativeinventory/score/Tab,andDOS11regressions PASS.
Previous475+4+62/fullintro receiptskeepec19identity;doNOTrelabelthem18be.

NextF69 original20page/footer tests PASS actual5816/2798/275e/276c/26ea/25dc/
3660,onlyBIOSrawinput/textsink. No sound91f6=0;pagecounter4. Enter/Escape and
controller11-asEnter accepted;Space,letter,arrow,F1,Tab,CtrlS,CtrlPignored.
Viewerflushesinput via25b6,pagewaitdoesnot. Nativeec19actualauthoredswordviewer
closesonletterA contrarytooriginal;panelpixels/cachecleanupstillcorrect.
Receipttext-page-native-before/summary.json explicitlyhasretained_modalfalse.
ExistingnativechapelSpaceack receiptsarepre-correctionbehavior,notoriginalpaging
qualification. Need separate exactpage/footer wait;F60pauseordinary-key semantics
mustremainunchanged. F69productioncorrectionnotyetbuilt. WP6acceptancepending.


## WP6 acceptance qualified after F69 page/modal input correction

F69 finalcandidate8a9015fdf9ff35e97d4d63ac4d325e68adb63d3def0d70e599e70e59f7e60ad0
passesactualEnter/Escapeviewerphases,each10ignoredkeys,panelpixels/cachecleanup,
ignoredUp history1/input0 andpostmodalUp history0/input0. Original20actual5816/
2798/275e/276c/26ea/25dc/3660cases,only3e96BIOSsink/rawkeys. Originalpagequeue
preserved;footerflushes25b6;Enter/Escape/fire-asEnteraccepted,ordinarykeysignored.
Baselineec19letterA wronglyclosedviewer. Intermediate06b10filterspassbutmodalUp
history0contradictsoriginal1;finaldequeue/modalreader update retainsonly8708,
not8581movement,mouseflags orraw252alias. Nativelogicaldigitdialogs stayadapted.
F60pauseany-textkeysemanticsremainseparateand10cases PASS. Nativechapel nowchecks
Spaceignored thenEnterack;priorSpaceackreceiptsarehistoricalpre-correctiondata.
Cachedoriginal vsfreshnativepanel+console13240samples PASS samefinal8a90hash.
Allsame8a90:384HAVEKEY+384disabledpredicates,192inputdrain,10pause,activecentered
joystick/heldfire,parser,chapel/fullcommand-echo,CEkeys/autosave/slot0/coldrestore,
modernchooser,DOS11,fullintro/YM,bell/save2.929154636s,475CxxTestdebug/release+4CE+
62Snatcher PASS. Strictcacheguardrejectsfirstoldermissingvalue2capture before
nativeexecution;exactschemacachedfinal-stablecapture384PASS;guardretained.

Eighteen-row AGI-ATARIST-WP6-ACCEPTANCE.json isQualified. Fontscopeisqualified
optionalEnglishbitmap plusdocumentedCEarrow;fallbacknotclaimedglyphidentical.
Physicalkeyboard/gamepadarrival/countryfont/TOSvectors/analogdeadzone areexplicit
nativehostboundaries. NumericEscape safelykeepsdestinationunderownerexplicit
safe-nativeinstruction;nooriginalstalevalueclaim. WP5workpackage/4graphics
subsystem classifications were staleOpen/Unsupported despitecompletedmatrix and
closedissue;reconciled withprioractualevidence. WP6input/textsubsystems nowpointto
acceptancematrix. WP2/WP3/WP5/WP6/WP8qualified;remainingWP1/WP4/WP7/WP9 continue.
Parent34openforowneracceptance,detectionexperimental,rawresources/screensprivate,
ownerpathsunchanged,no push/release. CommitF69 ownedsource/tools/docs,thenclose301
andupdate34withreadback;continueVM/timing/infrastructure/finalintegration.


### Final VM and infrastructure qualification (F70-F74)

The finite acceptance matrices `AGI-ATARIST-WP1-ACCEPTANCE.json` through
`AGI-ATARIST-WP8-ACCEPTANCE.json` and the 102-row
`AGI-ATARIST-DISPATCH-ACCEPTANCE.json` are the current scope dispositions.
Historical checkpoints retain their own hashes and superseded gaps. They must
not be relabeled as fresh executions of another binary.

New reusable tools follow the existing native CLI isolation contract:

- `agi_atarist_clock.py`: actual original divider/counters plus existing
  protected-original clock reference; native mixer ticks/VM cycles/elapsed time.
- `agi_atarist_sound_pause.py`: real original sound IRQ across pause; native
  authored bell completion while VM cycles remain stopped.
- `agi_atarist_vm_readback.py`: 1024 object readback cases and five actual
  original resource command sequences/native cache lifecycle boundaries.
- `agi_atarist_object_flags.py`: 1350 states across fifteen actual commands.
- `agi_atarist_shutdown.py`: original silent/pending-sound TOS termination and
  native authored logic99 quit with clean host exit.

Use `--help` for exact arguments. Supply the immutable private PRG/raw images,
the private candidate executable, engine-data path and a new artifact directory.
Unicorn/Capstone are required for original CPU research; Pillow is required by
raster tools. Set PYTHONPATH to the existing private dependency installation when
those modules are not in the selected Python environment. `--reuse-original`
uses each tool's pinned identity/schema checks; never point it at an incomplete
or differently shaped capture. View/picture native cache ownership deliberately
differs from original arena tail invalidation. Original unsafe signed object
indices and stale numeric Escape stack bytes are not reproduced.

After native runs, bind final receipts without rerunning original corpora:

```powershell
python devtools/ce/agi_atarist_qualification_report.py --repo . --exe CANDIDATE --artifacts NEW_DIRECTORY --unit-log PRIVATE_UNIT_LOG --receipt PRIVATE_RUN/summary.json
```

Repeat `--receipt` for each current candidate run. The tool verifies PASS,
exact binary identity (including the native transcript when the old summary
omits it), rejected-attempt markers, all WP1-WP8 matrices and dispatch rows,
unit totals and committed AGI source. Its JSON is a private identity audit, not
another gameplay test. A shared working tree can contain unrelated owner edits;
the recorded source commit identifies committed AGI code, not a pristine entire
binary source tree.

The saves regression first proves real periodic autosave creation, then closes
that writer and reopens the same owned profile with period0 before comparing
hashes around rejected manual slot0 writes. This isolates the manual-write
contract from a legitimate concurrent periodic save. It preserves the original
save and uses the normal native owned-root preflight.
