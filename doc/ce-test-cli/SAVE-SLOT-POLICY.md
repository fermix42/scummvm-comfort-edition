# CE save-slot policy

This is the required development contract for new engines and changes to saving,
loading, autosave, metadata or save choosers. The comparison below records the
engines audited so far; it does not claim that every CE engine has been audited.
Apply this contract during engine integration rather than waiting for an owner
report. Use the existing shared chooser and policy hooks. Document necessary
engine exceptions here and preserve compatible existing saves.

## Required integration checks

1. Declare the autosave slot and manual range explicitly through the existing
   meta-engine hooks. Engines without autosave must not advertise a fake autosave.
2. Apply the same permissions in original and modern choosers, list and grid,
   keyboard activation and normal save APIs. A disabled button alone is insufficient.
3. Check bounds and manual/automatic destination permissions in the backend
   before opening files or modifying an index. Preserve internal game slots.
4. Provide correct empty and occupied reserved-slot metadata. Do not advertise
   nonexistent files as loadable. Preserve load/delete access to real autosaves.
5. Prevent pre-load autosaving from replacing the requested autosave, including
   resolved session aliases. Retain legacy filenames, formats and ownership.
6. Verify manual saving, rejected reserved-slot writes, real autosave creation,
   metadata and cold restores with isolated saves. Check both empty and occupied
   reserved rows through the chooser. Record the tested executable and any
   uncompleted runtime checks; compilation or source review is not a runtime pass.
7. Update this document's engine table and evidence when changing a policy.

Owner-requested comparison: AGI Atari ST KQ2, Snatcher, Nox Archaist,
MacVenture, Gooka, Operation Stealth (Cine), and Castle Master (Freescape).

## Common contract for engines with autosave

- The shared Load chooser opens at the first entry (slot 0 when present), in
  both list and grid views, regardless of its remembered position. The Save
  chooser continues to restore its remembered position.
- Slot 0 belongs to autosave. Manual choices start at 1, except Snatcher,
  whose slots 1â€“4 belong to its original game service.
- `MetaEngine::isSaveSlotAllowed()` declares writable manual slots. The shared
  `gui/saveload-dialog.cpp` uses that policy and protected metadata to show a
  labeled reserved row with Save disabled. Both list and grid use this policy.
- An empty slot 0 has a valid metadata descriptor, label `Autosave`, write
  protection, and no deletion permission. It is not listed as a loadable file.
- Existing autosaves remain loadable and deletable in the Load chooser,
  matching Snatcher. They cannot be overwritten in the Save chooser.
- Loading an autosave never overwrites it with a pre-load autosave. Snatcher
  and Castle Master already implemented this; MacVenture and the shared loader
  used by Gooka now enforce it too, comparing resolved save-file identities.
- Backend save entry points reject manual writes to 0 and automatic writes to
  manual slots before opening files or changing an index.
- Existing save bytes, session ownership and legacy filenames are preserved.
  Existing manual saves in a newly reserved slot remain loadable; the normal
  framework warning protects them from an automatic overwrite.
- Save choosers retain occupied slots owned by another Play Session as locked
  entries. Filtering a session must not expose another session's file as an
  empty writable slot or allocate it for a new grid save. Load filtering remains
  separate from this protection; existing flat native slot ranges do not change.

| Engine/path | Autosave | Manual slots | Notes |
|---|---:|---:|---|
| AGI | 0 | 1â€“999 | Both original and modern chooser; ST registry/movement saves use format 15, read legacy 12/13/14 with explicit missing-history fallback; other AGI formats unchanged |
| Snatcher | 0 | 5â€“99 | Slots 1â€“4 remain internal; existing migration unchanged |
| MacVenture | 0 | 1â€“999 | Existing slot policy and metadata; snapshots require a stable world with no suspended scripts, queued work, active sound, About presentation or pending input; saving and loading are rejected during window movement or resizing; a versioned CE tail preserves random and interface state, including Amiga character scrolling and proportional controls, while retaining the legacy world prefix and earlier tail versions; failed writes do not create ownership metadata |
| Gooka | 0 | 1â€“99 | Added explicit policy and normal-API guard |
| Operation Stealth / Cine | 0 | 1â€“99 | Original picker already excluded 0; modern/API aligned |
| Castle Master / Freescape | 0 | 1â€“99 | Session banks, load handles and legacy .000/.999 preserved |
| Blue's Treasure Hunt / SCUMM HE | 0 | 1–99 | English Windows owner acceptance covers playability, saving/loading in each hunt and automatic disc changes; native boundary, player/session, list/grid reservation and I/O rollback checks pass; internal temporary slot 255 retained; see TREASUREHUNT.md |
| Nox Classic | Disabled | 1â€“2 | Original two-slot policy retained |
| Nox Modern | Disabled | 0â€“999 | Slot 0 is a normal manual slot; no autosave exists |
| Macintosh Hoyle I | Disabled | None (setup/preferences only) | Snapshot writes rejected by normal API and script backend; original setup files retained |
| Macintosh Hoyle II | Disabled | None (setup/preferences only) | Snapshot writes rejected by normal API and script backend; original preference formats retained |
| Macintosh SQ3 | Disabled | 0â€“99 | Slot 0 is manual; no fake Autosave row. Shared CE chooser with either original-dialog preference; legacy filenames and formats retained |
| The Big Red Adventure / Parallaction (DOS, Amiga) | 0 | 1â€“99 | Shared CE chooser from the game menu and normal APIs; legacy manual slot 0 stays loadable and protected by the framework overwrite warning; versioned CE snapshots retain the bra.### filename convention; internal slot 999 is not a manual destination |

Nox is an intentional exception, not an autosave-reservation example. Its
engine and meta-engine both return -1 for the autosave slot. This audit does
not enable Nox autosave or change either saved mode.

BRA's former save/load callbacks were unimplemented. Its CE snapshot backend
supports framework autosaving to slot 0 at stable gameplay polling points. Manual
saves require normal gameplay outside dialogue, movement, scrolling, pending
actions and script-disabled save regions. Both chooser preferences use the shared
CE chooser. The backend rejects out-of-range writes, manual writes to slot 0 and
automatic writes to other slots before opening a file. Automatic saving also
requires unpaused gameplay outside the game menu and active script callbacks.
A bounded, checksummed decoder validates the snapshot before scheduling
scene restoration; restoration does not replay location-entry commands. Successful
normal save/load APIs retain the shared play-session ownership hooks. This is a
new ScummVM snapshot format, not support for original-interpreter save files.
Nippon Safes' existing payload format and internal completion file are retained;
this BRA implementation does not qualify Nippon's save backend.

The three early Macintosh SCI targets retain SCI's disabled framework autosave;
internal dialog loops are not safe automatic-save points. They must not display
a fabricated Autosave file. SQ3 slot 0 is an ordinary manual destination, not
an autosave reservation. Automatic requests are rejected for every destination.
The Hoyle collections do not provide gameplay snapshots: their existing setup
and preference file operations remain intact. Compatible existing snapshot
files are not deleted or renamed and retain load/delete access.

The scoped policy hook and filename-based backend apply bounds before I/O;
Hoyle snapshot writes are refused, and SQ3 manual destinations are 0â€“99.
The original-dialog preference routes these targets to the shared CE chooser
instead of enabling an unchecked write path. Other SCI platforms and generations
keep their existing behavior. Successful SQ3 saves/loads invoke the shared CE
ownership hooks; an untracked legacy load does not inherit another run's history.

Native regression tools: `test_sci_mac_save_policy.py` exercises declared
permissions, direct production API/script backend rejection, configured-but-
disabled periodic autosave, occupied-slot protection, manual boundaries, cold
restore, dialog availability and play-session ownership. The bounded
`input/logical/save_policy_probe` adapter only accepts slots -1/0/1/99/100 and
invokes production save/load entry points; it does not assign game state.
`test_sci_mac_save_chooser.py` exercises list/grid mouse and keyboard saving,
overwrite, cancel and restore with either original-dialog preference. Grid
qualification uses the existing GUI-scale setting in an isolated profile.
Native validation of these additions is recorded separately below.

BRA regression tools: `test_bra_save_policy.py` uses normal game input to collect
an inventory item, then checks manual slots 1/99, reserved and out-of-range
rejection, real periodic autosave, metadata, ownership, non-destructive autosave restore,
corrupt/checksum/truncated/foreign-platform rejection and cold restore.
`test_bra_save_chooser.py` exercises the actual game menu and shared list/grid
choosers with either original-dialog preference, including empty and occupied
reserved slot zero, manual overwrite, cancellation, autosave restore and list deletion. The bounded native
`save_policy_probe` invokes production APIs; it accepts only -1/0/1/99/100/999
and does not assign game state. Runtime qualification is scoped to the opening
and first playable room, not a complete walkthrough of every part.

### BRA autosave validation â€” November 30, 2026

The Release build passed with zero warnings/errors. DOS and Amiga passed real
periodic autosave creation, reserved-slot manual rejection, automatic destination
bounds, autosave metadata and session ownership. Loading slot 0 restored inventory
and position without changing its payload, including a cold restart. Legacy manual
slot-zero snapshots remained loadable, protected and unchanged; the normal pending
autosave warning appeared and cancellation preserved the file.

All eight platform/view/dialog-preference chooser combinations passed empty and
occupied reserved-slot protection, slot-one saving and overwrite, cancellation
and autosave restore. List views also passed deletion of the test-created autosave.
Malformed snapshot rejection and manual cold restores passed alongside these checks.
Changed-line standards and the portable-storage source contract passed. Private
receipts bind this candidate's executable identity; qualification remains scoped
to the opening and first playable room, rather than every scene or game part.

### BRA manual-save baseline â€” November 30, 2026

The clean-environment Release build passed with zero warnings/errors. Both DOS
and Amiga passed manual boundary saves, automatic/out-of-range rejection with
unchanged file inventories, occupied-slot protection, metadata, restored inventory
and position, play-session ownership and cold restores. Invalid headers, checksum
damage, truncated payloads and foreign-platform snapshots were rejected without
changing gameplay or save payloads. All eight platform/view/dialog-preference
chooser combinations passed manual-zero save, overwrite, cancellation and
restore; the four list combinations also passed deletion of the test-created
manual zero. Configured periodic autosave created no files. Reserved-autosave
rows and autosave creation are inapplicable because autosave is disabled.
The portable-storage source contract and a Nippon Safes startup smoke passed.
Private receipts bind the executable tested and installed in CE Test; this is
not an original-interpreter save-format or full-game compatibility claim.

### Macintosh SCI0 validation â€” November 29, 2026

The required clean-environment Release build passed with zero warnings/errors.
Native checks passed all three scoped target policies, including 51 rejected
API/script save or load requests with unchanged file inventories. SQ3 manual
slots 0, 1 and 99, metadata, occupied-slot automatic-request rejection, cold
restore and session ownership passed. Loading an untracked legacy save clears
the previous session; loading a tracked save restores its owner. A pre-existing
slot-zero checkpoint cold-restores without changing its bytes.

List and grid mouse/keyboard save, overwrite, cancel and restore passed with
both original-dialog preference values; list deletion of test-created manual
slot zero also passed. Both Hoyle preference formats still cold-reload. The
inventory layout, DOS card-game control and strict portable-storage source and
runtime checks passed. Autosave creation/reserved-autosave rows are inapplicable
to these disabled-autosave targets; timed checks and direct automatic requests
verify that no autosave is created. Private receipts bind the exact executable
and fixture hashes. Other SCI titles are outside this scoped policy audit.

## Findings and changes

The first AGI implementation missed the shared manual-slot policy hook. The
later chooser fix added it. This audit checked the existing engines instead
of introducing another chooser implementation.

Snatcher already supplied the complete reservation pattern. MacVenture already
had the hook and manual-write guard, but lacked consistent empty-slot metadata
and automatic-request bounds. Gooka inherited saving without those explicit
guards. Cine protected its original picker but not its normal save API, and
listed a nonexistent autosave as a load choice. Castle Master's backend and
session file policy were already correct; its reserved-slot metadata needed
alignment. Their existing engine-specific formats and slot capacities remain.

Source owners: `engines/agi/metaengine.cpp`, `engines/agi/saveload.cpp`,
`engines/snatcher/metaengine.cpp`, `engines/snatcher/engine_save.cpp`,
`engines/nox/metaengine.cpp`, `engines/nox/save_policy.h`,
`engines/macventure/metaengine.cpp`, `engines/macventure/saveload.cpp`,
`engines/gooka/metaengine.cpp`, `engines/gooka/saveload.cpp`,
`engines/cine/metaengine.cpp`, `engines/cine/various.cpp`,
`engines/freescape/metaengine.cpp`, and
`engines/freescape/games/castle/castle.cpp`.

## Validation

The native CLI's `saves` response exposes the actual manual permission,
write-protection, deletion and autosave metadata. Engines without a specialized
test command can use normal save/load APIs through the base native CLI adapter;
availability checks and engine-specific load handles are retained. These
commands are opt-in, operate under the owned portable root, and add no arbitrary
path or game-state editor.

`test_standard_save_policy.py` exercises real manual saves, rejection of slot
0, periodic autosaving, metadata and loading through normal engine APIs.
`test_macventure_save_chooser.py` exercises real list/grid input for foreign
Play Session slot protection, allocation, own-slot overwrite, cancellation,
reserved manual slot zero and bounded overlay coordinates. Its coverage is
scoped to stable opening gameplay; it does not establish original equivalence.
`test_kq2_atarist_modern_slots.py` additionally exercises actual modern chooser
activation for empty and occupied slot 0, then saves through slot 1 in that
chooser. `test_kq2_atarist_saves.py` covers keys, the original chooser and cold
restores. Existing Gooka, Snatcher and Castle Master pilots remain available
for their real-game and session-specific checks.

Final candidate validation (2026-11-27): SHA-256
`d22f0e3822e1bf164038075a9194a86b8ec90a3c3c3c0e95fb20993b09c8fc25`.
Build succeeded with zero warnings/errors. Fresh native runtime checks passed
for AGI's original and modern choosers, automatic slot 0 and cold restores;
MacVenture's normal saves, autosave metadata and non-destructive autosave load;
and Castle Master's periodic autosaves, separate sessions and cold restores.
Gooka's real-game pilot passed manual slot-0 rejection, manual saves and cold
restore; periodic autosave creation was not confirmed by the separate probe.
Operation Stealth compiled and was source-reviewed, but the runtime pilot did
not reach a saveable state. Snatcher and Nox were source-audited; their production
save implementations were unchanged. Strict portable-storage checks passed.
Evidence is under workspace `validation/save-slot-consistency-20261127/final`.


### AGI Play Session ownership regression

`devtools/ce/test_agi_play_sessions.py` exercises real original-dialog and API
saves under sessionA, native save-list ownership, restores from sessionB back to
A, legacy untracked-load clearing, and periodic autosave ownership after cold
relaunch. AGI's save/load overrides explicitly invoke shared metadata hooks only
after success; the base Engine implementation is bypassed by these overrides.
This adds no slot-policy or payload-format change. F75 records the pre-fix
missing sidecars and corrected executable identity. Existing slot0,chooser,
cold-save and DOS11 regressions pass alongside the session test.

### Amiga MacVenture native dirty-state handoff

Amiga death clears the game-level unsaved prompt flag when its deferred
requester becomes ready, after pending console work. D7 alone preserves dirty
state. Successful Amiga loading clears the old flag before the restored-room
open setter; that setter can mark the game dirty even when the room was already
open. Macintosh retains clean-after-load behavior. Failed loads return before
either mutation. These boundaries preserve save bytes, slot permissions, autosave
ownership and the prohibition on dead-world snapshots. Native qualification of
these changes is pending; they do not establish complete menu or failure handling.

Successful Amiga state replacement also discards pending gameplay input before
publication and at the final load boundary. The event manager collects once per
boundary and preserves system/global events in queue order; failed loads do not
reach these boundaries. Native transition qualification of this addition is pending.

Amiga manual saves attempted through the game chooser report backend failure with
Retry/Cancel. Retry selects a destination again; cancel retains the unsaved flag.
Chooser cancellation before an attempt remains separate from a failed write.
Autosaves continue through the normal backend without this modal recovery loop.
Focused native failure-injection qualification is pending.
