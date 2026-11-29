# Early Macintosh SCI application interface

The scoped Hoyle I, Hoyle II and SQ3 implementation composes a Macintosh
application surface around the existing 480x300 game content. Script coordinates
remain independent of the surrounding menu bar and window position.

Menus use the script-provided command model and the shared Macintosh menu
implementation. Dialog decorations preserve script hit bounds and stacking
order. Text editing supports selection, Cut/Copy/Paste and Undo through the
ordinary SCI control path. Compatibility-sensitive command and protocol keys
are preserved.

The opt-in native test adapter exposes bounded observations for real mouse and
keyboard integration tests. It does not assign arbitrary script state.
`test_sci_mac_application.py` exercises menu dispatch, credits dialogs, window
movement and keyboard tracking in isolated profiles.

The six scoped color/monochrome native interface cases passed during the source
review. Host fullscreen switching, presentation and broader gameplay remain
[owner checks](ce-sci-mac-acceptance.md); these automated cases do not replace
full game qualification. Reference media and test receipts are kept private.
