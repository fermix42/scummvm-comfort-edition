# Atari ST KQ2 interpreter fidelity audit

Audit date: 2026-11-27. **CE is a working, partial reimplementation, not a
fully faithful implementation of this interpreter.** Confirmed differences
affect movement, parsing, distance tests, room-edge positioning and colors.
Four original commands remain unimplemented. Keep detection experimental.

This audit covers the supplied KQ2 VERSION 1.0 `KQ.PRG`, SHA-256
`7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e`.
It does not generalize these findings to later Atari ST AGI interpreters.
All addresses below are offsets from the original PRG text base, after its
28-byte header. CE executable tested:
`d22f0e3822e1bf164038075a9194a86b8ec90a3c3c3c0e95fb20993b09c8fc25`.
Production engine code and the owner installation were not changed by this audit.

## Method and coverage

`devtools/ce/audit_agi_atarist.py` independently executes original machine code
with Unicorn M68000, walks the actual disk resources and compares explicit CE
source contracts. Source models are **not compiled CE-handler differential tests**.
A separate native CE pilot confirms the parser defect through normal input.
The original game also ran afresh in the custom Hatari CLI with original STX
disks, unmodified scripts, native IKBD input and automatic disk swaps.

- Original PRG: 30,666 text bytes, 5,580 data bytes and 1,296 BSS bytes;
  symbol bytes are excluded from CPU memory initialization. Linear inventory of 171
  frame prologues and 610 call sites. This is not complete function/CFG discovery:
  hand-written routines need not have frame prologues.
- Complete original dispatch inventory: commands 1–87, conditions 1–15,
  plus return/control handling. The generic CE V1 table extends beyond both
  original ranges. No supplied readable script uses those extra opcodes.
- All 123 readable logics parsed: 6,460 command sites, 3,960 condition sites,
  and no branch destination outside an instruction boundary/end of code.
  Static sites include potentially unreachable code; computed reachability is
  not established. Logic 98 has a preserved dangling resource pointer.
- 2,862 original CPU cases: 1,880 arithmetic cases, 700 comparison cases,
  256 speed values, four movement-step cases, four room borders, two missing
  commands and 16 distance cases. There are 22 mismatching cases, **not 22
  distinct defects**. New-room cases stub listed resource/display/reset helpers.
- Original parser executed for 987 inputs covering all 477 dictionary entries,
  uppercase variants and adversarial commands; 24 differ from the CE source model.
  Unknown-word display is stubbed; tokenization, lookup and acceptance are real.
- All 101 original pictures rendered by original CPU code into visual and
  priority planes. All 186 views structurally walked: 229 loops, 946 cels,
  with no oversized RLE rows. These are not all-picture/all-sprite CE comparisons.
- Fresh CE beach comparison: 25,829 background pixels match original picture 1
  after palette-index normalization and aspect-coordinate mapping. Actual object
  rectangles and a fixed cursor rectangle are excluded. Other rooms and priority
  planes are not covered by that screenshot comparison.
- Fresh original and CE unskipped intros pass. The original reaches rooms
  97/104/1 and produces non-silent PCM; CE reproduces the sound-0 register hash
  and hat-animation positions. This does not establish a complete playthrough.

## Confirmed findings

### F01 — movement step interpreted as a variable (high)

Original opcode `0x43` at `$0c1c` reads destination x/y through variables,
but reads step size as an **immediate byte** (`$0c6c–$0c7e`). Zero retains
the old step. CE `cmdMoveObjF()` dereferences all three operands.
With operand 4 and v4=7, the original uses step 4; CE uses 7. In normal gameplay
v4 is the water flag, making this difference particularly significant.

There are 16 static sites in logics 0, 18, 63, 65, 66, 72, 73, 91, 92, 93,
101, 155 and 164; eight sites request literal step 4. The other eight request
zero. The table's `nvvvv` annotation is not evidence of original operand types.
CE owner: `engines/agi/op_cmd.cpp`, `cmdMoveObjF`.

### F02 — parser normalization and rejection differ (high)

Original `$4362` parses at most five significant words. `$4428` normalizes
spaces, and `$4480` performs dictionary lookup. Punctuation is not normalized
using CE's later-AGI separator/removal rules. Unknown words abort acceptance
instead of publishing a partial command. Apostrophes can be significant:
the original recognizes dictionary entry `graham's` (ID 132), while CE removes
the apostrophe and fails lookup. Six known words are capped at five originally.

Fresh native CE reproduction: `look tree`, `look tree xyzzy`, and `look tree!`
all print “The leaning palm trees sway in the ocean breeze.” The original CPU
parser accepts the first command and rejects the latter two. The generic
`condSaid2()` accepts the two-word prefix left by CE's parser, explaining the
unknown-word command incorrectly executing a valid action.
CE owners: `engines/agi/words.cpp`, `engines/agi/op_test.cpp`.

### F03 — distance uses later AGI rules (medium)

Original `0x4b` at `$0e24` computes center-x Manhattan distance without a drawn
flag guard and writes the low byte of the sum (`$0eb4`). CE `cmdDistance()`
returns 255 for undrawn objects and clamps drawn-object distance to 254.
Original examples: coincident undrawn objects return 0; distance 259 becomes 3.
CE's undrawn result is 255 in both cases. There are 32 sites across 23 logics.
The audit proves the command contract difference, not that every site reaches
an affected object state in normal play. Owner: `engines/agi/op_cmd.cpp`.

### F04 — four original commands are missing (medium)

| Opcode | Original entry | Original behavior | Current CE |
|---|---:|---|---|
| `44` | `$0ca2` | Print prompt, read up to four numeric characters, store parsed number | `cmdUnknown` |
| `45` | `$0cfa` | Take inventory item indexed by a variable; set its location to 249 | `cmdUnknown` |
| `46` | `$0d2a` | Indirect assignment: `v[v[first]] = v[second]` | `cmdUnknown` |
| `47` | `$0d6c` | Print a variable index and its value | `cmdUnknown` |

All 13 static sites are in logic 99. Its complete runtime reachability and
debug UI interactions are not qualified. The CPU tests verify the `45` and
`46` state effects; `44`/`47` are disassembly findings. Original `52` is a
no-op; CE logs it as unknown, which is a diagnostic discrepancy.

### F05 — left-edge room entry differs by one pixel (medium)

Original room setup `$4298` sets x to `159 - width` after crossing the left
edge. CE `newRoom()` uses `160 - width`. With width 6 the original gives 153,
CE gives 154. Other tested border entries agree: y167, x0, y37. The CPU case
stubs resource/display helpers, so it establishes entry coordinates rather
than the full subsequent redraw. Owner: `engines/agi/cycle.cpp`.

### F06 — generic ST palette differs from this release (medium)

The original 16-word RGB palette is present at `$8d76`; it is not inferred
solely from screenshot brightness. Two entries differ from `PALETTE_ATARI_ST`:

| Index | Original 3-bit RGB | CE 3-bit RGB |
|---|---|---|
| 4 | `(7,0,0)` | `(5,0,0)` |
| 12 | `(7,4,5)` | `(7,2,3)` |

Original emulator screenshots corroborate the colors. The general 238-versus-255
maximum intensity difference between captures is a separate display-mapping issue;
it is not counted as a palette-content defect. Any correction must be scoped to
this interpreter edition rather than changing later ST releases globally.
Owners: `engines/agi/palette.h`, `engines/agi/graphics.cpp`.

### F07 — zero speed state differs, effective cadence currently agrees (low)

Original `$0bf0` clamps zero to one before storing speed. CE stores zero;
its main-loop delay clamps zero to one later. Thus this is a state/save/inspection
discrepancy, **not evidence that zero currently runs faster**. Nonzero values
1–255 agree in the original opcode contract. Owner: `engines/agi/op_cmd.cpp`.

### F08 — random sequence is not original (fidelity difference)

Original `$4daa` updates a 16-bit seed with `seed = seed * 0x7c4d + 1`, then
returns the low byte XOR high byte. `random` (`$03fa`) retries values over 250.
CE uses `Common::RandomSource::getRandomNumber(250)` and shared motion randomness.
Range compatibility does not establish matching encounters/wandering, reproducible
seeds, or save/restore random-state fidelity. Initial seed sources and full
consumer order remain unqualified. This is separate from deterministic opcode bugs.

## Whole-interpreter coverage and remaining qualification

| Area | Established | Remaining fidelity boundary |
|---|---|---|
| Disk/resource addressing | INITDIR, packed addresses, bounds, all references; raw image preservation | Original disk-error/retry/UI behavior and alternate dumps |
| Detection/version | Exact known PRG identity for this audit; both images required by detector | `0x1120` selects a command family, not a proven ST revision number |
| Variables/arithmetic | Raw versus named slots; cap250, byte wrap, nonzero tests, comparisons | All opcode side effects/invalid operands; no compiled-handler corpus yet |
| Script control | All dispatch entries and static branches inventoried; persistent/exclusive/global paths reviewed at `$3876` | Exhaustive IF/OR/NOT combinations, scheduler transitions and all debug paths |
| Picture renderer | Original decoder `$45f8`, all 101 planes; beach background comparison | All CE planes; fill/line edge cases, scene transitions and overlays |
| Views/composition | All view structures/RLE bounded; selected intro and bell animation evidence | All original sprite pixels, mirrors, clipping, sorting, restoration and transparency |
| Motion/collision | Step and room-edge defects established; priority/collision routines `$1c10`, `$1d62` identified | Follow/wander/blocks/water/land/priority15 and shared motion/cycler storage differential cases |
| Input/controllers | Original direction/controller tables recovered at `$7c3a`, `$7c5e`, `$7c9a` | Full keyboard repeat, diagonal/joystick events, queue ordering and alternate keyboard mode |
| Parser/text/UI | Complete dictionary input corpus; live CE parser defect; prior prompt/paging captures | Exact ST font, all text wrapping/attributes, status/inventory/show-object/numeric dialogs |
| Timing/sound | Original interrupt `$399e`, 60ms timer; fresh intro trace and PCM; prior bell evidence | PAL/NTSC/TOS variants, pause/restore/stall behavior and analog hardware audio |
| RNG | Original recurrence and rejection recovered | Initial seed and complete consumer-order comparison |
| Saves/restart | CE schedule persistence/slot protection previously tested | Original save format comparison, original-to-CE imports, every live-state round trip |
| TOS/platform lifecycle | Boot, keyboard prompts, disk swaps, intro and shutdown in Hatari/EmuTOS | Original Atari TOS versions, memory sizes, disk failures, monochrome/alternate monitor modes |

Owner-requested F5 save/F7 restore/F9 restart and F2 recall are CE interface
choices. Original controller table assigns F3 to controller 3, F5 to 5, F7 to 7;
the current remap must not be presented as a byte-for-byte original key table.
Portable storage, modern choosers and [slot-0 reservation](SAVE-SLOT-POLICY.md)
are deliberate CE behavior. They must remain consistent even when original
disk-format save dialogs differ. CE format 12 does not claim original ST-save
interoperability. Sound-phase continuation after restore is also not exact:
the saved snapshot completes the pending notification so scripts can restart sound.

Prior sound corpus, console, bell and save receipts remain historical evidence
for their named executable hashes. They are not silently counted as fresh tests
of this executable. A comprehensive inventory is not exhaustive semantic proof.

## Reproduction and evidence

From the authoritative source checkout, with Unicorn and Capstone installed:

```powershell
python devtools/ce/audit_agi_atarist.py `
  --interpreter '<private original KQ.PRG>' `
  --game '<directory containing kq2st1.img and kq2st2.img>' `
  --output '<new private report.json>' `
  --pictures-dir '<new private original-picture directory>'
```

The script refuses a different interpreter hash and existing output. Original
assets, interpreter bytes, decoded planes and raw CPU reports stay private.
This report, facts about routine behavior and reusable audit code are source
artifacts. No game script or resource was repaired/replaced.

Private evidence: workspace `validation/atarist-fidelity-audit-20261127`:
`audit-verified.json` (CPU/parser/palette/key/source inventory and picture hashes),
`verified-pictures/` (original visual and priority planes),
`original-intro/summary.json`, `ce-intro/summary.json`,
`ce-parser/summary.json`, and `beach-verified.json`.
Earlier provisional files are retained and superseded by those named results.
`devtools/ce/compare_agi_atarist_beach.py` reproduces the screenshot comparison
using `--audit`, `--screenshot`, `--state` (the CE intro summary), `--picture`
(original picture 001 visual plane), and a new `--output` JSON file.

Recommended implementation order: F01 movement, F02 parser, F03 distance,
F05 room edge, F06 scoped palette, F04 missing commands, then F07/RNG and the
unqualified subsystem cases. Fixes need original-contract and native CE regressions;
successful intro playback alone is insufficient acceptance.

## Complete original dispatch ledger

Every original dispatcher entry is listed below. A handler name means an
implementation exists; it does not certify its full behavior. Finding IDs
refer to the sections above. Return (`00`), IF (`ff`), goto (`fe`) and condition
control markers are handled outside the command table.

| Kind | Opcode | Original text address | CE handler | Static sites | Audit note |
|---|---:|---:|---|---:|---|
| commands | `01` increment | `$0064` | `cmdIncrement` | 4 | Mapped; full contract not certified |
| commands | `02` decrement | `$009c` | `cmdDecrement` | 73 | Mapped; full contract not certified |
| commands | `03` assignn | `$00ca` | `cmdAssignN` | 524 | Mapped; full contract not certified |
| commands | `04` assignv | `$00e8` | `cmdAssignV` | 20 | Mapped; full contract not certified |
| commands | `05` addn | `$0118` | `cmdAddN` | 107 | Mapped; full contract not certified |
| commands | `06` addv | `$0154` | `cmdAddV` | 6 | Mapped; full contract not certified |
| commands | `07` subn | `$01a2` | `cmdSubN` | 45 | Mapped; full contract not certified |
| commands | `08` subv | `$01de` | `cmdSubV` | 47 | Mapped; full contract not certified |
| commands | `09` load.view | `$022c` | `cmdLoadView` | 452 | Mapped; full contract not certified |
| commands | `0a` animate.obj | `$0274` | `cmdAnimateObj` | 73 | Mapped; full contract not certified |
| commands | `0b` new.room | `$0306` | `cmdNewRoom` | 280 | F05 border |
| commands | `0c` draw.pic | `$0322` | `cmdDrawPicV1` | 101 | Mapped; full contract not certified |
| commands | `0d` print | `$0366` | `cmdPrint` | 1099 | Mapped; full contract not certified |
| commands | `0e` status | `$038c` | `cmdStatus` | 3 | Mapped; full contract not certified |
| commands | `0f` save.game | `$039e` | `cmdSaveGame` | 1 | Mapped; full contract not certified |
| commands | `10` restore.game | `$03b0` | `cmdLoadGame` | 3 | Mapped; full contract not certified |
| commands | `11` init.disk | `$03cc` | `cmdInitDisk` | 1 | Mapped; full contract not certified |
| commands | `12` restart.game | `$03de` | `cmdRestartGame` | 3 | Mapped; full contract not certified |
| commands | `13` random | `$03fa` | `cmdRandomV1` | 37 | F08 RNG |
| commands | `14` get | `$0426` | `cmdGetV1` | 46 | Mapped; full contract not certified |
| commands | `15` drop | `$0462` | `cmdDrop` | 45 | Mapped; full contract not certified |
| commands | `16` draw | `$049c` | `cmdDraw` | 205 | Mapped; full contract not certified |
| commands | `17` erase | `$04b0` | `cmdErase` | 78 | Mapped; full contract not certified |
| commands | `18` position | `$04c4` | `cmdPositionV1` | 220 | Mapped; full contract not certified |
| commands | `19` position.v | `$04f4` | `cmdPositionFV1` | 44 | Mapped; full contract not certified |
| commands | `1a` get.posn | `$0548` | `cmdGetPosn` | 106 | Mapped; full contract not certified |
| commands | `1b` set.cel | `$0590` | `cmdSetCel` | 55 | Mapped; full contract not certified |
| commands | `1c` set.loop | `$05b2` | `cmdSetLoop` | 51 | Mapped; full contract not certified |
| commands | `1d` end.of.loop | `$05d4` | `cmdEndOfLoopV1` | 63 | Mapped; full contract not certified |
| commands | `1e` reverse.loop | `$061c` | `cmdReverseLoopV1` | 20 | Mapped; full contract not certified |
| commands | `1f` move.obj | `$0668` | `cmdMoveObj` | 83 | Mapped; full contract not certified |
| commands | `20` set.view | `$06d8` | `cmdSetView` | 291 | Mapped; full contract not certified |
| commands | `21` follow.ego | `$06fe` | `cmdFollowEgo` | 14 | Mapped; full contract not certified |
| commands | `22` block | `$0768` | `cmdBlock` | 0 | Mapped; full contract not certified |
| commands | `23` unblock | `$07ac` | `cmdUnblock` | 0 | Mapped; full contract not certified |
| commands | `24` ignore.blocks | `$07b6` | `cmdIgnoreBlocks` | 62 | Mapped; full contract not certified |
| commands | `25` observe.blocks | `$07d0` | `cmdObserveBlocks` | 20 | Mapped; full contract not certified |
| commands | `26` wander | `$07ea` | `cmdWander` | 10 | Mapped; full contract not certified |
| commands | `27` reposition | `$081c` | `cmdRepositionV1` | 25 | Mapped; full contract not certified |
| commands | `28` stop.motion | `$088a` | `cmdStopMotionV1` | 21 | Mapped; full contract not certified |
| commands | `29` start.motion | `$08a4` | `cmdStartMotionV1` | 10 | Mapped; full contract not certified |
| commands | `2a` stop.cycling | `$08be` | `cmdStopCycling` | 41 | Mapped; full contract not certified |
| commands | `2b` start.cycling | `$08d8` | `cmdStartCycling` | 27 | Mapped; full contract not certified |
| commands | `2c` stop.update | `$08f2` | `cmdStopUpdate` | 3 | Mapped; full contract not certified |
| commands | `2d` start.update | `$090c` | `cmdStartUpdate` | 0 | Mapped; full contract not certified |
| commands | `2e` program.control | `$0926` | `cmdProgramControl` | 21 | Mapped; full contract not certified |
| commands | `2f` player.control | `$0930` | `cmdPlayerControl` | 8 | Mapped; full contract not certified |
| commands | `30` set.priority | `$0946` | `cmdSetPriority` | 86 | Mapped; full contract not certified |
| commands | `31` release.priority | `$0970` | `cmdReleasePriority` | 28 | Mapped; full contract not certified |
| commands | `32` add.to.pic | `$098a` | `cmdAddToPicV1` | 10 | Mapped; full contract not certified |
| commands | `33` set.horizon | `$09fc` | `cmdSetHorizon` | 20 | Mapped; full contract not certified |
| commands | `34` ignore.horizon | `$0a0e` | `cmdIgnoreHorizon` | 9 | Mapped; full contract not certified |
| commands | `35` observe.horizon | `$0a28` | `cmdObserveHorizon` | 1 | Mapped; full contract not certified |
| commands | `36` load.logics | `$0a42` | `cmdLoadLogic` | 161 | Mapped; full contract not certified |
| commands | `37` object.on.water | `$0a70` | `cmdObjectOnWater` | 3 | Mapped; full contract not certified |
| commands | `38` load.pic | `$0a8a` | `cmdLoadPicV1` | 98 | Mapped; full contract not certified |
| commands | `39` load.sound | `$0aca` | `cmdLoadSound` | 68 | Mapped; full contract not certified |
| commands | `3a` sound | `$0af8` | `cmdSound` | 51 | Mapped; full contract not certified |
| commands | `3b` stop.sound | `$0b1e` | `cmdStopSound` | 24 | Mapped; full contract not certified |
| commands | `3c` set.v | `$0b28` | `cmdSetV` | 407 | Mapped; full contract not certified |
| commands | `3d` reset.v | `$0b42` | `cmdResetV` | 643 | Mapped; full contract not certified |
| commands | `3e` toggle.v | `$0b5a` | `cmdToggleV` | 0 | Mapped; full contract not certified |
| commands | `3f` new.room.v | `$0b74` | `cmdNewRoomF` | 10 | F05 shared room setup |
| commands | `40` call | `$0b9e` | `cmdCallV1` | 1 | Mapped; full contract not certified |
| commands | `41` quit | `$0bea` | `cmdQuitV1` | 2 | Mapped; full contract not certified |
| commands | `42` set.speed | `$0bf0` | `cmdSetSpeed` | 23 | F07 zero state |
| commands | `43` move.obj.v | `$0c1c` | `cmdMoveObjF` | 16 | F01 step operand |
| commands | `44` get.num | `$0ca2` | `cmdUnknown` | 7 | F04 missing |
| commands | `45` get.v | `$0cfa` | `cmdUnknown` | 1 | F04 missing; CPU case |
| commands | `46` assign.v | `$0d2a` | `cmdUnknown` | 1 | F04 missing; CPU case |
| commands | `47` printvar | `$0d6c` | `cmdUnknown` | 4 | F04 missing |
| commands | `48` get.priority | `$0db6` | `cmdGetPriority` | 6 | Mapped; full contract not certified |
| commands | `49` ignore.objs | `$0de8` | `cmdIgnoreObjs` | 42 | Mapped; full contract not certified |
| commands | `4a` observe.objs | `$0e06` | `cmdObserveObjs` | 18 | Mapped; full contract not certified |
| commands | `4b` distance | `$0e24` | `cmdDistance` | 32 | F03 distance |
| commands | `4c` object.on.land | `$0eba` | `cmdObjectOnLand` | 4 | Mapped; full contract not certified |
| commands | `4d` set.priority.v | `$0ed4` | `cmdSetPriorityF` | 5 | Mapped; full contract not certified |
| commands | `4e` show.obj | `$0f0c` | `cmdShowObj` | 38 | Mapped; full contract not certified |
| commands | `4f` load.global.logics | `$0f20` | `cmdLoadGlobalLogicV1` | 1 | Mapped; full contract not certified |
| commands | `50` display | `$0f4c` | `cmdDisplay` | 20 | Mapped; full contract not certified |
| commands | `51` prevent.input | `$0fec` | `cmdPreventInputV1` | 3 | Mapped; full contract not certified |
| commands | `52` ... | `$0ff6` | `cmdUnknown` | 0 | Original no-op; CE warning |
| commands | `53` text.screen | `$0ffa` | `cmdTextScreen` | 1 | Mapped; full contract not certified |
| commands | `54` graphics | `$1010` | `cmdGraphics` | 1 | Mapped; full contract not certified |
| commands | `55` clear.text | `$102e` | `cmdClearTextV1` | 17 | Mapped; full contract not certified |
| commands | `56` discard.view | `$1036` | `cmdDiscardView` | 7 | Mapped; full contract not certified |
| commands | `57` discard.pic | `$1048` | `cmdDiscardPic` | 20 | Mapped; full contract not certified |
| conditions | `01` equaln | `$1e4e` | `condEqual` | 815 | 700 comparison cases shared across 01–07 |
| conditions | `02` equalv | `$1e64` | `condEqualV` | 6 | 700 comparison cases shared across 01–07 |
| conditions | `03` lessn | `$1e7e` | `condLess` | 137 | 700 comparison cases shared across 01–07 |
| conditions | `04` lessv | `$1e94` | `condLessV` | 0 | 700 comparison cases shared across 01–07 |
| conditions | `05` greatern | `$1eae` | `condGreater` | 137 | 700 comparison cases shared across 01–07 |
| conditions | `06` greaterv | `$1ec4` | `condGreaterV` | 0 | 700 comparison cases shared across 01–07 |
| conditions | `07` isset | `$1ede` | `condIsSetV1` | 962 | 700 comparison cases shared across 01–07 |
| conditions | `08` has | `$1ef2` | `condHasV1` | 176 | Mapped; full contract not certified |
| conditions | `09` said | `$1f0e` | `condSaid2` | 1053 | Mapped; full contract not certified |
| conditions | `0a` posn | `$1fe2` | `condPosn` | 420 | Mapped; full contract not certified |
| conditions | `0b` controller | `$2014` | `condController` | 17 | Mapped; full contract not certified |
| conditions | `0c` obj.in.room | `$2024` | `condObjInRoom` | 0 | Mapped; full contract not certified |
| conditions | `0d` said | `$1f86` | `condSaid3` | 173 | Mapped; full contract not certified |
| conditions | `0e` have.key | `$2044` | `condHaveKey` | 2 | Mapped; full contract not certified |
| conditions | `0f` said | `$1f58` | `condSaid1` | 62 | Mapped; full contract not certified |
# Historical audit status

This document preserves the initial November 27 audit, including then-missing
handlers and provisional numeric-editor observations. Current evidence is in
`AGI-ATARIST-QUALIFICATION.json`. Original execution subsequently established
three entered numeric characters; the fourth buffer byte is the terminator.
Subsequent implementation and bounded qualification in the ledger supersede
historical defect status here. They do not establish complete interpreter fidelity.
