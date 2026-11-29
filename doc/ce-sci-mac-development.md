# Early Macintosh SCI development

This change integrates the reviewed CE implementation for Macintosh Hoyle I,
Hoyle II and Space Quest III onto the published development baseline.
Tracking: [Macintosh SCI work](https://github.com/fermix42/scummvm-comfort-edition/issues/305).

## Implementation

Hoyle I selects a coherent SCI0 interpreter profile. The early Macintosh
renderer retains separate script and physical coordinates, bounds vector-line
footprints and preserves saved visual, priority and control maps. Color and
monochrome modes use installed game resources; no game assets are included.

The application interface uses the shared Macintosh window/menu facilities,
resource-backed fonts and normal script command dispatch. It supports window
movement, modal decorations and text editing without replacing game logic.

The three targets keep framework autosave disabled. SQ3 uses manual slots 0–99
and the shared CE chooser. Hoyle setup/preference operations remain separate
from gameplay snapshots. See the [save-slot policy](ce-test-cli/SAVE-SLOT-POLICY.md).
Other SCI platforms retain their existing interfaces and behavior.

## Review and verification

The standards review corrected a monochrome palette-index bounds defect,
strengthened resource ownership and made header dependencies explicit.
Synthetic regressions compile actual graphics code and cover monochrome
patterns/opcodes, saved maps, cel rendering and line footprints.

The reviewed source passed a clean-environment engineering Release build,
changed-code standards checks, strict-storage tests and six isolated native
application-interface cases: all three targets in color and monochrome.
These are bounded regression results, not exhaustive gameplay or original-
interpreter qualification. Existing compatibility flags are unchanged.

[Application behavior](ce-sci-mac-application-interface.md) and the
[owner checklist](ce-sci-mac-acceptance.md) describe the remaining human checks.
Detailed research and validation receipts remain private.
