# Blue's Treasure Hunt integration

Issue #2 integrates the complete two-disc game under one launcher target. The
English Windows implementation received personal owner acceptance on December 13,
2026. Automated checks cover integration boundaries; owner playtesting separately
confirmed full playability, saving/loading in each hunt and automatic disc changes.

## Extracted installation

Point the launcher at a directory containing `disc1` and `disc2`. Each directory
contains that disc's extracted files, including its own `data` movie directory.
Do not combine or overwrite resources from the two discs.

For Windows, each disc requires `Blue'sTreasureHunt-DiscN.he0`, `.(a)`, `.he2`,
`.he4`, and either its `.exe` cursor source or an extracted `.he3`, together with
`Blue'sTreasureHunt.(b)` and the movie files. Names are matched without regard
to case. For Macintosh, the corresponding resource names use ` (0)`, ` (a)`,
` (2)`, ` (4)` and `Blue'sTreasureHunt (b)`; the cursor source is the original
application. Preserve resource forks when extracting
Macintosh files. Editions must match across the two discs.

The current completeness fingerprint supports the English media revision used
for Windows qualification. Both index files must be known detector revisions.
Required resource lengths, the complete movie/level filename-and-length inventory
and movie headers are checked. Extra non-game documentation is harmless. Missing
individual movies, missing levels and truncated required files are rejected.
This is an installation check, not a full integrity hash of every game asset.

Single-disc layouts are rejected. The detector returns one complete-installation
identity. Disc selection belongs to runtime and save state. The engine switches
through CE's chained-engine mechanism after releasing the previous interpreter.

## Saves

The shared CE chooser reserves slot 0 for Autosave and permits manual slots
1–99. The backend rejects manual slot-0 writes and automatic writes to manual
slots. Original internal temporary slot 255 is separate from public saves.

CE snapshots retain the interpreter state, disc and player identity, and that
player's native progress files in a checksummed bundle. Loading a snapshot from
the other disc requests a fresh engine with that disc's resources before restore.
No pre-load autosave is requested. Automatic saving requires a stable gameplay
state with no active movie, cutscene, transition or native file operation.
Successful restoration starts a fresh autosave interval; a due timer cannot
immediately replace the checkpoint just loaded.

Native progress replacements are staged. Superseded progress is retained under
recovery filenames rather than silently merged or discarded. Existing profiles
and saves must be backed up before migrating older separate-disc targets. An
older target pointing directly to a disc can resolve its complete parent layout,
but automatic consolidation of conflicting target namespaces is not yet qualified.

Handoff parameters are transient until the destination interpreter has initialized
the correct player. Failed preflight leaves the source interpreter and its stored
disc preference intact. Snapshot replacement retains the previous file until a
staged write succeeds. Restores validate and cache the snapshot, then restore native
progress before changing the VM. A failed partial progress replacement rolls back
the attempted files, including the file whose publication failed.

These are recoverable I/O protections, not a guarantee against power loss or a
permanently failed drive. Failed rollback retains staging/previous files rather
than overwriting recovery evidence; subsequent writes refuse those collisions.

### Previous separate-disc targets

Keep one existing target as the unified target to retain its profile, saves and
CE session identity. Change its game-data path to the complete installation root.
While CE is closed, the migration helper can copy missing native player/progress
files from the other old target into that target's namespace:

```text
python -B devtools/ce/migrate_treasurehunt.py --saves SAVE_DIRECTORY --from-target OLD_DISC2_TARGET --to-target EXISTING_UNIFIED_TARGET
python -B devtools/ce/migrate_treasurehunt.py --saves SAVE_DIRECTORY --from-target OLD_DISC2_TARGET --to-target EXISTING_UNIFIED_TARGET --apply
```

The first invocation prints the copy/conflict plan. Applying a conflict-free plan
copies files without overwriting originals or existing destinations. Conflicting
player lists or progress stop the entire application of the plan; resolve the
choice explicitly from backups rather than merging records. Equivalent compressed
files are recognized by their decompressed contents. Failed copies remove only
the newly created destinations. Profiles, CE session registries, snapshot files
and sidecars are preserved. This helper migrates native progress, not ownership
between independent CE sessions or unsupported historical snapshot formats.

## Required qualification

- Complete detection once; missing disc/resource/movie rejection.
- Real gameplay and internal transitions in both directions.
- Manual saves on each disc, cold restores, and opposite-disc runtime restores.
- Periodic Autosave, empty/occupied reserved-row metadata, deletion and unchanged
  Autosave bytes when loading it.
- List/grid chooser behavior and direct backend slot-boundary rejection.
- Multiple players, separate CE sessions, legacy progress and save compatibility.
- Transition/save/restore failures preserve prior saves and unrelated players.
- Separate coverage records for Windows and Macintosh editions.

Read-only native CLI observations include disc, transition state and save
eligibility alongside SCUMM room, input and script state. Input tests must use
ordinary game controls; fixtures and source checks do not establish gameplay
completion or interpreter equivalence.

The opt-in logical input `save_policy_probe` accepts operation `manual` or
`automatic` with slot -1/0/1/99/100 and calls the production save backend.
Successful writes still require normal save eligibility. The read-only logical
input `save_policy_metadata` queries the actual reserved-slot descriptor on
demand. Neither accepts filenames, scripts or state assignments. The Python
client's `startup_slot` uses the normal cold-restore launch option.

## Local qualification — November 30, 2026

The Windows English installation was exercised with native input through player
creation, the initial tutorial, hunt selection and the first gameplay rooms.
Manual saving, protected slot-0 rejection, restoration after moving rooms and
restoration of the original CE session after saving under another session passed.
A corrupted snapshot was rejected before restoration.

`test_treasurehunt_saves.py` reuses isolated checkpoints from that genuine pilot.
It verifies cold manual and Autosave restores, actual timer-driven autosaving,
empty/occupied Autosave metadata, unchanged Autosave bytes on load, both session
owners, manual slot 99 and seven rejected backend writes with unchanged files.
Its launch tests reject invalid cold-restore slot values before starting a game.

A separate assisted fixture using the game's existing unlock configuration
exercised native handoffs in both directions, selected-hunt continuation, runtime
restores across discs, and a cold Disc 2 checkpoint overriding the last Disc 1
preference. The Disc 2 checkpoint is a stable interactive tutorial state. This
fixture is not evidence of completing the preceding hunts or a full playthrough.

The shared grid Save chooser displays the reserved Autosave tile; attempted
activation did not replace its bytes. Paused dialogs suppress periodic autosave.
Exhaustive list/grid mouse, keyboard, overwrite and deletion coverage remains
open. The migration helper passes six focused preservation/conflict/failure
tests; this does not establish every historical save variant's compatibility.

Macintosh runtime behavior, other editions, multiple game-player profiles,
complete playthroughs and native I/O fault injection remain unqualified. Keep
these limits distinct from the completed Windows native checks above.

## Integration validation and acceptance — December 13, 2026

The resumed audit preserved the existing implementation and checkpoints. It
corrected premature handoff-preference publication and VM restoration before
native progress replacement. The save format remains version 1. The shared
engine gained a protected timer-reset helper; Treasure Hunt is its only caller,
so other engines retain their existing autosave behavior.

Fresh native CLI checks of the final Windows Release executable cover:

- One unified result from the complete English Windows installation, including
  network game data; rejection of single-disc layouts, missing archives, an
  individual missing movie/level and truncated movies.
- Genuine second-player creation and initial hunt input, preservation of the
  existing player's files, independent CE Play Sessions, player switching through
  saves and a cold second-player restore.
- Native handoffs both ways using the explicitly assisted unlock fixture,
  continuation into the selected hunt, manual Disc 1/2 checkpoints, opposite-disc
  runtime restores and cold restores overriding the opposite disc preference.
- Existing version-1 snapshots and native progress, normalization of an old
  direct-disc target without changing its save namespace, and six migration
  preservation/conflict/failure tests.
- Actual periodic Autosave, manual slot boundaries, cold Autosave, unchanged
  Autosave bytes on restore, empty/occupied reserved rows in list/grid views,
  mouse/Return protection and locked saves belonging to another CE session.
  Normal list-chooser saving, confirmed manual/Autosave deletion and Autosave
  restoration use the real GUI through native input.
- Failed manual and automatic snapshot publication, rollback after partial native
  progress replacement, invalid snapshot rejection, failed handoff preflight and
  successful retry after restoring a missing movie in an isolated media fixture.

The reusable runners are `test_treasurehunt_saves.py`,
`test_treasurehunt_players.py`, `test_treasurehunt_transitions.py`,
`test_treasurehunt_chooser.py` and `test_treasurehunt_recovery.py` under
`devtools/ce`. They require owned isolated roots and locally available game data;
assets, player fixtures and raw receipts are not distributed. The recovery runner
uses explicitly controlled opaque progress-file payloads and bounded one-shot
I/O faults; it is not gameplay-completion evidence. GUI tests wait on dialog
state rather than engine frames while a modal dialog is active.

The owner subsequently confirmed the game is fully playable, saving/loading works
for each hunt and CD swapping happens automatically as intended, then authorized
committing and pushing the accepted feature. This personal acceptance is separate
from the automated checks: the assisted transition fixture does not prove the
preceding hunts were completed.
Macintosh runtime and other media revisions remain unqualified; the available
Macintosh extraction lacks the required original cursor application. Do not infer
Macintosh support from the Windows checks. Historical snapshot formats predating
the CE bundle and automatic merging of conflicting old target namespaces are
not supported by these tests.

For play, use the existing unified Windows entry with the complete
installation root. Open the CE menu with F5 for manual Save/Load; the game's own
player/progress controls remain available. Test the first two hunts, progress
into the later hunts on Disc 2 and return to the earlier hunts without relaunching.
Keep manual checkpoints on both discs, quit fully and restore each one from a
cold start. Also check a second player/Play Session and an Autosave restore.
The feature is accepted for a future CE release; acceptance does not itself
publish a release or change the version.
