# Early Macintosh SCI development status

The earlier gameplay milestone is retained for the tested Macintosh Hoyle I,
Hoyle II and Space Quest III variants. The WP3/WP4 application-interface
extension now passes its bounded native qualification. See
[application interface](ce-sci-mac-application-interface.md).
Compatibility flags remain unchanged. The issue tracker is
[#305](https://github.com/fermix42/scummvm-comfort-edition/issues/305).

## Implementation

Hoyle I now selects a coherent SCI0-late interpreter profile in the old-resource
detection path. Existing kernel-family, graphics-feature and audio-generation
selection follow that profile. Legitimate SCI01 selection is preserved.

The 480x300 graphics path keeps script coordinates at 320x200. Pixel queries,
port bounds, transition clears and saved visual/priority/control rectangles use
the corresponding coordinate spaces. Views distinguish script-sized images
from images already supplied at physical resolution. Vector lines clip their
script endpoints before scaling and keep their complete footprint inside the
physical maps.

Color mode continues to report sixteen colors. The `macintoshbw` render mode
adds a dedicated two-color 480x300 path for the three targets. It reads required
patterns from the installed game's resources, handles monochrome picture/view
color mappings and reports two colors to scripts. It requires the game's
interpreter resource fork; unsupported or ambiguous pattern resources produce
an explicit error. No game pattern assets are included in CE source.

Automatic early Macintosh audio selection prefers the Mac0 software
synthesizer. Explicit user choices are preserved. The opt-in native test
controller can record mixer output inside its owned profile and inspect bounded
audio, graphics, text and gameplay observations.

## Bounded verification

The required Release build passes with zero warnings and errors. Compiled
component checks cover coordinate queries, blackout rectangles, saved maps,
both view-resolution paths, monochrome resource handling and guarded line
bounds. Tests use synthetic fixtures and actual CE method bodies; these are
distinct from full-engine gameplay tests.

Native checks cover:

- Complete selected kernel-name tables for both Macintosh Hoyle games.
- Sixteen-color and two-color display dimensions and color-count agreement.
- Hoyle I Klondike, Crazy Eights and Hearts deals; Hoyle II Klondike and Golf,
  including stock draws and a Golf score change.
- Shared Macintosh frame/menu presentation, per-game commands and item states,
  original script-owned About/credits pages, native-style dialogs, keyboard
  navigation, title-bar dragging and mouse selection after coordinate conversion.
- Actual Edit menu Cut/Copy/Paste/Clear/Select All/Undo, partial mouse selection
  and Command-Z in an editable field; disabled commands outside that context.
- Hoyle I Save Setup and Hoyle II deck, table-background and difficulty settings
  across cold launches, using their existing preference formats.
- SQ3 movement, LOOK text, a real manual save, matching stationary actor state
  after cold restore, restart and unchanged existing save files.
- Mac0 selection, recorded synthesized output, sound switching and pause/resume.
- Strict storage contracts and isolated launch/Unicode/relocation boundaries.
- DOS, Amiga and Atari ST SCI0 controls with actual deals, stock draws and return
  to selection; legitimate DOS SCI01 gameplay movement/parser input; a later
  Macintosh SCI puzzle-scene interaction; version inspection and clean quit.

The native adapter's map checks compare script reads with independently mapped
physical reads without modifying game state. Its actor and text histories do
not prove that an animation or dialog is currently active.

## Acceptance limits

Acceptance uses functional equivalence: correct game logic and input, readable
and appropriately positioned presentation, working music/effects and timing,
reliable lifecycle, and retained behavior in the bounded controls. Exact
pixels, waveforms, random sequences, incidental OS details and unobserved
hardware features are not acceptance requirements. The Macintosh application
interface is required; the classic frame, menus and associated game functions
are included in the implemented and tested scope. SQ3 parser commands, movement,
inventory, save/restore and restart have direct functional evidence.

No known functional defect remains in the exercised scenarios. These are
representative tests, not complete playthroughs or qualification of every
Macintosh variant. The later Macintosh control exercised its available 320x200
path; its application resource fork was unavailable for native 2x font testing.
Separate component checks cover the shared 2x saved-map path. Owner presentation
and listening checks are normal candidate review, not unresolved implementation
requirements. See the [acceptance and owner checklist](ce-sci-mac-acceptance.md).

Use `devtools/ce/test_sci_profile.py`, `test_sci_mac_cels.py`,
`test_sci_mac_bits.py`, `test_sci_mac_lines.py`, `test_sci_mac_mono.py` and
`test_sci_mac_audio.py`, `test_sci_mac_application.py` and
`test_sci_hoyle_gameplay.py` for focused regression checks. Native scenarios require
separate owned test profiles and installed game data. Detailed research and
validation artifacts are retained privately.
