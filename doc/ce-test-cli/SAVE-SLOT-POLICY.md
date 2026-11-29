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
  whose slots 1–4 belong to its original game service.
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

| Engine/path | Autosave | Manual slots | Notes |
|---|---:|---:|---|
| AGI | 0 | 1–999 | Both original and modern chooser; ST registry/movement saves use format 15, read legacy 12/13/14 with explicit missing-history fallback; other AGI formats unchanged |
| Snatcher | 0 | 5–99 | Slots 1–4 remain internal; existing migration unchanged |
| MacVenture | 0 | 1–999 | Existing slot policy and guard, completed metadata/bounds |
| Gooka | 0 | 1–99 | Added explicit policy and normal-API guard |
| Operation Stealth / Cine | 0 | 1–99 | Original picker already excluded 0; modern/API aligned |
| Castle Master / Freescape | 0 | 1–99 | Session banks, load handles and legacy .000/.999 preserved |
| Nox Classic | Disabled | 1–2 | Original two-slot policy retained |
| Nox Modern | Disabled | 0–999 | Slot 0 is a normal manual slot; no autosave exists |

Nox is an intentional exception, not an autosave-reservation example. Its
engine and meta-engine both return -1 for the autosave slot. This audit does
not enable Nox autosave or change either saved mode.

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
