# Macintosh SCI0 functional acceptance and integration handoff

November 29, 2026. Scope: the tested English Macintosh Hoyle I, Hoyle II and
Space Quest III variants and their shared early SCI graphics/audio paths.
The earlier WP0–WP7 gameplay acceptance is retained. WP3 and WP4 now also cover
the Macintosh application interface; see the
[interface extension](ce-sci-mac-application-interface.md). The updated local
candidate is prepared for owner review. Integration and release publication
remain separate decisions.

## Acceptance standard

The completion standard is functional equivalence, as directed by the owner:
correct semantics and gameplay; readable, faithful presentation; appropriate
color/monochrome output; recognizable music/effects and meaningful timing;
reliable preferences/save/restore/restart/quit; the distinctive Macintosh
application frame, menus, credits, dialogs and input; and preserved regression
controls.

Earlier requirements for exact glyph/raster matches, waveform identity,
hardware-specific controller reproduction without a game requirement, original
incidental OS detail matching are replaced by those functional criteria.
Macintosh application presentation and menu functionality are required.
This does not waive missing graphics,
bad text placement, broken input, audible faults, stalled cues or destructive I/O.
No such functional failure remains in the exercised native scenarios.

| Package | Functional acceptance evidence |
|---|---|
| WP0 | Required interpreter, display, resource and audio contracts established sufficiently for native implementation; reference-tool limitations and nonessential differences explicitly separated |
| WP1 | Coherent SCI0-late Hoyle I selection; complete selected kernel tables; retained legitimate SCI01 and other-platform behavior |
| WP2 | Correct map coordinates, saved rectangles, bounds and line footprint; native dealing/stock changes, dialogs, scene movement and transitions back to selection |
| WP3 | Shared Macintosh frame/title bar, native font and dialog presentation, script-owned About/credits; retained 480x300 game content in color and monochrome with matching script color counts |
| WP4 | Per-game application menus, enabled states, keyboard shortcuts/navigation, menu-driven start, mouse/window dragging and actual editing operations; parser, inventory and representative Hoyle interactions retained |
| WP5 | Mac0 selection and synthesis; music/effects, one-shot completion and ambience, paused ticker/silent samples, resume, sound switching and clean shutdown; no waveform identity requirement |
| WP6 | Both Hoyle preference formats cold-reload; actual SQ3 manual save and cold restore with matching actor state; restart and preserved saves; existing CE storage/save policy retained |
| WP7 | Final build and native subsystem/gameplay checks; DOS/Amiga/Atari ST card gameplay, legitimate SCI01 movement/parser input and a later Macintosh puzzle interaction |

## Evidence reuse and limits

The final required Release build passed with zero warnings/errors. Its own
native checks cover all three games in color and monochrome, game-specific
commands, editing, actual card/stock interactions, SQ3 lifecycle and parser,
preferences, audio and retained cross-platform controls. Earlier component
matrices cover unchanged coordinate, cel, saved-map, line and monochrome method
bodies; they are historical component evidence, not fresh whole-engine runs.

Native SQ3 command, movement and lifecycle results provide direct functional
evidence. Minor raster/font/control appearance
differences are acceptable while text and controls remain readable and usable.

Unobserved audio-controller extensions, exact random sequences, incidental OS details,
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
candidate manifest are maintained privately. The existing test installation is
the owner review target; promotion to the release installation requires a
separate owner request.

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
- **Macintosh interface:** open Apple/About and advance every credits page;
  use each game's application menus to start a game and change settings. Check
  enabled/disabled items, Command shortcuts and Escape/arrow/Return navigation.
  In an editable field, try mouse selection, Cut/Copy/Paste and Undo.
- Drag the Macintosh title bar, then verify game and dialog mouse targets.
  Repeat essential menu/game interactions windowed and fullscreen. Automated
  native qualification uses isolated offscreen rendering and does not exercise
  physical host display-mode switching.
- **SQ3:** finish the opening sequence, walk, LOOK and open inventory. Save to
  an unused manual slot, quit/relaunch and restore; verify position and inventory.
  Pause/resume sound, restart and confirm the saved game remains available.
- Select an inventory item, read and dismiss its description, then close
  inventory with OK. Check that background titles/buttons do not overlap the
  description and that returning to inventory restores its frame and controls.
- Check that closing dialogs restores the background, text is legible and placed
  appropriately, familiar music/effects are recognizable, and no stuck sound or
  shutdown hang appears.
