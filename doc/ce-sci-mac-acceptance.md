# Macintosh SCI0 functional acceptance and integration handoff

November 29, 2026. Scope: the tested English Macintosh Hoyle I, Hoyle II and
Space Quest III variants and their shared early SCI graphics/audio paths.
All applicable WP0–WP7 functional acceptance criteria are complete. This is a
local integration candidate; owner installation, merging and release publication
are separate decisions.

## Acceptance standard

The completion standard is functional equivalence, as directed by the owner:
correct semantics and gameplay; readable, faithful presentation; appropriate
color/monochrome output; recognizable music/effects and meaningful timing;
reliable preferences/save/restore/restart/quit; and preserved regression controls.

Earlier requirements for exact glyph/raster matches, waveform identity,
hardware-specific controller reproduction without a game requirement, original
OS decoration matching, or successful original SQ3 emulator automation are
replaced by those functional criteria. This does not waive missing graphics,
bad text placement, broken input, audible faults, stalled cues or destructive I/O.
No such functional failure remains in the exercised native scenarios.

| Package | Functional acceptance evidence |
|---|---|
| WP0 | Required interpreter, display, resource and audio contracts established sufficiently for native implementation; reference-tool limitations and nonessential differences explicitly separated |
| WP1 | Coherent SCI0-late Hoyle I selection; complete selected kernel tables; retained legitimate SCI01 and other-platform behavior |
| WP2 | Correct map coordinates, saved rectangles, bounds and line footprint; native dealing/stock changes, dialogs, scene movement and transitions back to selection |
| WP3 | Readable selection, status, cards and narrative dialogs; both 480x300 color and monochrome modes with matching script color counts; no overlapping selection text or corrupted backgrounds in reviewed scenes |
| WP4 | Native menus, mouse targets, text input, valid/invalid parser responses, inventory and representative Hoyle interactions; original emulator input limitations do not block supported native behavior |
| WP5 | Mac0 selection and synthesis; music/effects, one-shot completion and ambience, paused ticker/silent samples, resume, sound switching and clean shutdown; no waveform identity requirement |
| WP6 | Both Hoyle preference formats cold-reload; actual SQ3 manual save and cold restore with matching actor state; restart and preserved saves; existing CE storage/save policy retained |
| WP7 | Final build and native subsystem/gameplay checks; DOS/Amiga/Atari ST card gameplay, legitimate SCI01 movement/parser input and a later Macintosh puzzle interaction |

## Evidence reuse and limits

The final required Release build passed with zero warnings/errors and reproduced
the previously qualified executable hash. Existing successful coordinate, cel,
saved-map, line and monochrome component matrices therefore remain applicable;
they were not rerun simply to increase test counts. Fresh functional checks
extend the earlier native results rather than relabeling startup-only controls
as gameplay tests.

Native SQ3 command, movement and lifecycle results provide direct functional
evidence. Availability of a particular original emulator automation path is not
an independent implementation requirement under this standard. Minor raster/font/control appearance
differences are acceptable while text and controls remain readable and usable.

Unobserved audio-controller extensions, exact random sequences, OS decorations,
other Macintosh variants and full playthroughs remain outside this bounded
acceptance. The later Macintosh control lacks its application resource fork for
native 2x fonts; the available normal-resolution path and shared 2x map component
checks pass. No broad compatibility rating or support-flag promotion is inferred.

## Integration review

The changes are coherent local commits covering interpreter selection, graphics,
monochrome rendering, audio selection, bounded test instrumentation and focused
regressions. No Macintosh emulator is introduced into production SCI. Unrelated
engine work is excluded from the prepared integration series.

Review the source series against its recorded base, retain the native test
controller isolation and storage/save policies, and rerun affected tests if the
implementation changes during integration. Detailed evidence and the exact
candidate manifest are maintained privately. Existing owner installations have
not been updated.

## Owner gameplay checklist

Use the owner-approved candidate and an appropriate test profile. This checklist
is a short review of the accepted implementation, not an exhaustive playthrough.

- **Hoyle I:** deal Klondike and draw stock; start Crazy Eights or Hearts, choose
  opponents and play a turn. Try a menu/dialog, save a changed setup, quit and
  reopen to confirm the preference.
- **Hoyle II:** play a Klondike/Golf stock move; try Easy/Hard. Change deck and
  table color from the selection screen, then reopen and confirm preferences.
- **Both collections:** check color and monochrome readability, card/suit
  distinction, menu hit targets, sound on/off and volume, and clean quit.
- **SQ3:** finish the opening sequence, walk, LOOK and open inventory. Save to
  an unused manual slot, quit/relaunch and restore; verify position and inventory.
  Pause/resume sound, restart and confirm the saved game remains available.
- Check that closing dialogs restores the background, text is legible and placed
  appropriately, familiar music/effects are recognizable, and no stuck sound or
  shutdown hang appears.
