# Early Macintosh SCI application interface

This extension covers the tested English Macintosh Hoyle I, Hoyle II and Space
Quest III releases. It extends WP3 and WP4 in issue #305 beyond the earlier
gameplay milestone. The application-interface extension has passed bounded
native qualification and is prepared for owner review.

## Presentation and integration

The Macintosh application presentation is enabled by default. Shared
`graphics/macgui/` window, menu, drawing and font infrastructure supplies the
classic application frame, title bar, Apple menu and Macintosh menu tracking.
The interface is part of the rendered game presentation, so the same composition
and hit conversion apply in a host window and fullscreen.

The game retains its 480x300 physical content and 320x200 script maps. The
surrounding application surface is 512x364. Input is converted at the content
boundary, including after a title-bar drag; the SCI game buffers, saved-map
payloads, collision coordinates and game logic are independent of the chrome.
Color composition uses an alpha-capable format to keep opaque black distinct
from shared MacGUI transparency. The monochrome game path retains two-color
output and its resource-backed mappings.

Menu labels, item IDs, game commands and dynamic attributes come from SCI's live
script-owned menu model. Each game retains its own menu structure. About and
credits use the installed game's scripts and text. Menus dispatch ordinary SCI
commands; they do not replace the game's handlers or inject game state. Native
control glyphs are decoded from installed SCI resources where applicable, with
shared Macintosh system fonts for application presentation. No game resources
or credit text are embedded in this implementation.

## Application behavior

- Persistent application menu and separate content status line.
- Apple/About and original credits pages, Help and game-specific commands.
- Script item enablement plus application context: unavailable Close and Edit
  actions are disabled, while an active text field enables appropriate actions.
- Menu mouse tracking, Command/Control accelerators and Escape/arrow/Return
  navigation. Tracking uses the engine's shared pause mechanism.
- Text selection and editing, including application-local Cut/Copy/Paste,
  Select All, Clear and Undo, through the existing SCI editor.
- Native fonts, framed dialogs, rounded button presentation and default outlines,
  retaining script content, hit targets and normal command handling.
- Dialog modality and bounded title-bar dragging. A menu-driven waiting title
  screen is valid application behavior; it is not an automatic hang criterion.

The established CE shared save chooser, manual-slot rules and portable storage
remain authoritative. The scoped [save policy](ce-test-cli/SAVE-SLOT-POLICY.md)
disables framework autosave, declares SQ3 manual slots 0–99, rejects Hoyle
gameplay snapshots and retains both collections' setup/preferences. Both
original-dialog preference values use the shared CE chooser. This does not introduce a Standard File/Finder emulator
or a second save backend. Decorative OS details and desk accessories are outside
scope. No separate chrome-hiding option is added in this extension; essential
application menus remain part of the default Macintosh presentation.

## Qualification and owner review

Use `devtools/ce/test_sci_mac_application.py` with original installed data and a
fresh owned root for real-input menu, credits, dragging and keyboard checks.
`test_sci_hoyle_gameplay.py` observes the game content independently of its
surrounding frame. Both tools retain evidence under the supplied test root.

SQ3 item descriptions also exercise nested script-drawn windows. The compositor
tracks their opaque bounds even when they have no native decoration, so a
background window's frame and buttons cannot cover foreground content. Native
titles are drawn once, with a smaller face for narrow windows.
`test_sci_mac_inventory.py` copies a supplied early-game save into its isolated
profile and checks inventory, item description, return, OK and preserved saves.
Its image check detects the background title bar crossing the description;
successful command dispatch or text-history inspection alone is insufficient.

The final Release candidate passed all six game/color-mode interface cases,
game-specific menu commands, actual Edit menu operations and mouse selection,
card deals and stock draws, SQ3 parser/movement/lifecycle, preferences and cold
restore, audio/menu pause, and retained DOS/Amiga/Atari ST gameplay, SCI01 and
later Macintosh controls. The required clean-environment Release build passed
with zero warnings and errors. The native checks use isolated offscreen
rendering; host fullscreen/windowed presentation remains in the owner review
checklist. Intermediate candidates and receipts are not final acceptance
evidence. Detailed reference material remains private.

For owner review, inspect both display modes, open Apple/About and advance all
credits pages, start a game from the application menu, try settings and keyboard
shortcuts, drag the application window, and repeat the essential interactions
windowed and fullscreen. Retain the gameplay/save checks in
[the owner checklist](ce-sci-mac-acceptance.md).
