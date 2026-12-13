# ScummVM Comfort Edition Changelog

This file tracks user-facing changes maintained in ScummVM Comfort Edition.

- 2026-12-13: Release CE v0.1.12 with four Amiga MacVenture adventures, unified two-disc Blue’s Treasure Hunt, Macintosh adventure improvements and save/compatibility fixes. See doc/ce-release/0.1.12.md.

- 2026-11-26: AGS: Restore the upstream missing-sprite drawing fallback: log a warning and use sprite 0 instead of terminating the game. Fixes Indiana Rodent's crash after the intro with original game files. Queued for the next release; see doc/ce-release/0.1.11.md.

- 2026-11-25: Release CE v0.1.10: Made Living Books: The Cat in the Hat fully playable; corrected AGI CGA RGB colors and dithering; fixed initial SDL Surface window sizing. See doc/ce-release/0.1.10.md.

- 2026-11-25: AGI: Correct v2/v3 CGA RGB rendering using Sierra's original odd/even picture mappings, separate view mappings and reserved sprite transparency. Use the original blue/green/red/brown palette and RGB monitor identifier. Preserve PreAGI and booter rendering; correctly double CGA pixels with hires fonts. Add original-driver mapping regression tests.

- 2026-11-25: SDL Surface: Honor explicit `--window-size=W,H` for the initial SDL2/SDL3 window independently of the rendering surface and scaler. Preserve normal default sizing, later manual resizing, and CE window-layout priority. Expose the option in SDL2/SDL3 builds without OpenGL and update its command-line help.

- 2026-11-25: Release CE v0.1.9 with experimental CoCo 3 OS-9 standalone/collection identities, plaintext caption fixes for King's Quest II and Mixed-Up Mother Goose, and headless AGI resource/timing inspection. Document the player-facing differences between the game variants. See doc/ce-release/0.1.9.md.

- 2026-11-22: Release CE v0.1.8 with native Snatcher, compact saves and faster startup, scene and flashlight fixes, CE cheats, external Gooka English data, and current native Nox support restored to the Windows package. Bundle both custom engine data files beside the executable. See doc/ce-release/0.1.8.md.

- 2026-11-18: AGS: Recognize additional eXoScummVM builds under their existing game IDs. Correct the supported AGS 2.50 and 2.51 registrations for Marty Chonks and Project Evilspy. Release as CE v0.1.7 with Nox excluded from the Windows package. See doc/ce-release/0.1.7.md.
- 2026-11-11: Detection: Fix the Macintosh resource parser crash during all-engine detection of Adventure: Welcome to the Genre. Validate complete fork/data/map regions, type and reference tables, names and resource payloads with overflow-safe arithmetic; preserve stream ownership and clean up partial maps. Keep valid raw, MacBinary and AppleDouble probing, including wide embedded-fork positions. Add 12 focused synthetic regression tests. Release as CE v0.1.6; see doc/ce-release/0.1.6.md.

- 2026-11-08: Release preparation: Prepare complete CE v0.1.5 on ScummVM 2026.4.0, with separate application/About CE identity and complete portable packaging; see doc/ce-release/0.1.5.md. Retain all prior CE engines, enhancements and strict portable storage.
- 2026-11-08: Gooka: Add Czech/English language selection, all 835 mapped text IDs, 127 editorial revisions, English wrapping and book-column layout, the off-screen opening subtitle, and optional aspect-preserving full-height intro/ending video scaling. Keep the engine experimental and original game assets external. Pin maintained fork ff162f3b121aa8e9a98d5d592f5f3f16d97110a4 with focused development receipts.
- 2026-11-08: Publication: Replace automatic rebuilding/publishing with the explicit immutable-candidate publisher, permanently retire the old workflow, and fix PowerShell CLI resolution and JSON argument handling. Candidate-only manual workflow and checksum/conflict/resumption safeguards are retained.

- 2026-11-08: Storage: Accepted strict executable-relative storage as permanent CE architecture. Managed external CLI destinations are rejected and legacy external INI storage values normalize to local defaults; no AppData fallback or automatic migration is provided.
- 2026-11-08: Release preparation: Prepared CE-specific v0.1.4 metadata and draft notes, clean-source portable packaging without internal test presets/logs, repeatable ZIP assembly, and non-overwrite publishing guards. Publication remains subject to owner authorization.

- 2026-11-07: Engine: Integrated the experimental Gooka engine from Kungergely/scummvm, enabled it in CE Windows builds, and added a revision-pinned updater with local-edit protection.

Format: `Date/timestamp: Category: Description/Explanation`

Timestamps use ISO 8601 local time with UTC offset. Entries are newest first.

- 2026-11-06T22:41:34-07:00: Release preparation: Consolidated official ScummVM v2026.4.0 support, all existing CE customizations, the opt-in native gameplay Test CLI and always-on executable-relative portable storage into one local development baseline. Prepared a complete portable Windows x64 package and separate automated evidence/human acceptance checklist; this does not publish or approve a release.

- 2026-11-06T22:11:01-07:00: Storage: Windows CE now keeps configuration, saves, CE session/achievement metadata, screenshots, logs and process temporary files beside its executable by default. Explicit storage overrides remain supported; internal storage paths serialize relatively for relocation. No legacy files are imported automatically. See `doc/ce-portable-storage/` for migration, verification and limits.

- 2026-11-06T11:10:00-07:00: Testing: Added an opt-in native `--test-cli` pipe interface to the normal Windows executable, with isolated profiles/saves, engine-thread input and bounded conditions, CE session inspection, TinyGL headless and hidden classic OpenGL modes, and an MI4 semantic/native-menu adapter. Actual retail menus create saves; the incomplete bare MI4 save path is explicitly rejected. See `doc/ce-test-cli/` for protocol, edition-specific workflows, evidence and limitations. Ordinary launches keep the interface inactive.

- 2026-10-24T11:02:08-07:00: Cheat: Added three independent Space Quest V Battle Cruiser options: infinite probes, probes that do not consume a turn, and probes that reveal Quirk's ships across all three sectors. All are off by default and respect CE's master cheat switch and Challenge Mode restrictions. Verified with a Windows Release x64 build, native tests covering all eight combinations, startup checks with cheats enabled and disabled, and user-confirmed in-game testing.
- 2026-10-23T19:41:15-07:00: Save/load: Fixed Trash Talkin' Edition saves disappearing from CE's session-filtered save list. Successful SCI saves now record their session ownership, both in-game and launcher restores recover the correct session, and older untracked saves load into a local Casual session with unknown history. Original save payloads and other SCI editions are unchanged.
- 2026-10-23T19:05:32-07:00: Patch: Added Space Quest V: Trash Talkin' Edition v0.2.12 support in the existing SCI engine, including recorded speech, speech-driven lip sync, the galactic atlas, enhanced animations and ending face overlays. Added hash-checked local preparation and ending-art recovery tools requiring the user's original game files and fan release; no game or voice assets are bundled. Original SQ5 detection remains supported. Verified with a Windows x64 build and focused intro, save/load, atlas and ending gameplay checks.
- 2026-10-13T16:36:49-07:00: Save/load: Added MI4 Windows play-session save banks with 160 slots per session, in-game save/load menus limited to the active session, and ScummVM list/gallery views ordered by native slot. Gallery thumbnails use existing save screenshots; legacy saves are preserved without changing the save format. Verified with isolated save-bank regression checks and live save/load/gallery testing.
- 2026-10-13T07:40:25-07:00: Build: Enabled and compiled Escape from Monkey Island (MI4) support for the Windows version in CE Windows builds.
- 2026-10-12T06:06:39-07:00: Achievements: Added Comfort Edition playthrough tracking with named sessions, active-run save grouping, local completion/abandon/archive/delete controls, durable playthrough API sync, casual-mode audit events, and repeat achievement event submission scoped to each playthrough.
- 2026-10-11T07:13:04-07:00: Achievements: Fixed Deja Vu Macintosh multi-step popup progress, including `Case File Curious`, to persist through the achievement sidecar/transient state instead of stale global config masks so each saved playthrough can unlock independently.
- 2026-10-11T06:45:26-07:00: Cheat: Added Deja Vu Macintosh `Turn counter` to show the live memory-loss turn count from the game's own counter, dynamically centered between the Self and Exits windows when enabled.
- 2026-10-11T05:56:34-07:00: Cheat: Restored MacVenture weekday checks to use the host calendar instead of always reporting Sunday, and added Deja Vu Macintosh `Force weekday` to treat real-world Sunday checks as Monday for testing and access to Pete's Gun Palace.
- 2026-10-11T05:32:03-07:00: UI: Fixed MacVenture losing endings so the New Game/Load/Quit dialog waits until all paged ending text has been read, preserving `Click to continue` access for long death endings such as Deja Vu's electric-chair path.
- 2026-10-10T21:11:21-07:00: Achievements: Corrected Deja Vu Macintosh `Clear Headed` to trigger only when the full memory-recovery chain completes after the glove-compartment photo starts the adult memories; removed the failed text-only hook and validated the achievement in live play.
- 2026-10-10T20:17:36-07:00: UI: Fixed MacVenture modal speech/text-entry dialogs so OK/CANCEL clicks are consumed by the dialog and no longer pass through to inventory objects behind the button; also kept dynamic object overlays in sorted draw order so Deja Vu mugger damage art appears correctly.
- 2026-10-10T16:50:55-07:00: UI: Fixed MacVenture container windows so open nested containers, such as Deja Vu's wall safe, close when the player leaves the location that made them reachable; validated with live Deja Vu safe testing.
- 2026-10-10T16:41:09-07:00: Achievements: Added save-slot sidecars for Comfort Edition achievement popup suppression so repeated gameplay hooks do not replay popups within the same saved playthrough, while new games still start with a clean popup slate; validated with live Deja Vu sidecar testing.
- 2026-10-10T15:07:49-07:00: UI: Updated Deja Vu Macintosh expanded desktop layout so the fixed command, scene, text, Self, and Exits windows are positioned relative to the larger desktop while inventory and container windows keep the original game-data cascade placement.
- 2026-10-10T14:16:35-07:00: Detection: Hardened Macintosh resource-map parsing so malformed or false-positive resource forks fail detection cleanly instead of aborting target upgrades.
- 2026-10-10T14:06:02-07:00: UI: Fixed MacVenture inventory/container z-order so newly opened container windows stay in front of the inventory window instead of being pushed behind it by the release click.
- 2026-10-10T12:49:25-07:00: Patch: Added `Patch: Expanded desktop` for Deja Vu Macintosh to provide a larger MacVenture desktop for spacing out movable interface windows, while keeping the original game viewport semantics and centering title/About presentation artwork within the expanded surface.
- 2026-10-10T11:35:07-07:00: UI: Fixed MacVenture `Clean Up` and `Mess Up` menu actions so choosing them with no active inventory/container window no longer crashes the game.
- 2026-10-10T09:58:29-07:00: UI: Restored the Deja Vu Macintosh `About Deja Vu...` presentation from the original resource-fork artwork, including the lamp, smoke animation, final team image, and Deja Vu-only menu gating.
- 2026-10-10T09:58:29-07:00: Patch: Added `Patch: Deja Vu speech cancel` for Deja Vu Macintosh so canceling glitched speech/text-entry prompts clears the pending command state.
- 2026-10-10T09:58:29-07:00: Achievements: Added Deja Vu Macintosh Comfort Edition achievement event hooks and bundled rule mappings for story, exploration, gambling, failure, and optional challenge moments.
- 2026-10-09T13:06:04-07:00: Patch: Added `Patch: Crop Cine display borders` for Future Wars and Operation Stealth to trim Cine's top presentation padding before fit-to-window scaling while preserving the bottom status/action text area, with mouse coordinates translated back to the original `320x200` game space.
- 2026-10-09T12:53:30-07:00: Docs: Documented that Cine/Operation Stealth can include black space inside the engine's `320x200` game surface, separate from backend fit-to-window side bars.
- 2026-10-09T11:44:29-07:00: Achievements: Added configurable Comfort Edition achievement popup cards with icon/title-only display, popup location choices, optional voice alert playback from `ce-achievements.dat`, challenge-mode accent color, longer card visibility, compact width sizing, and updated shipped theme packages.
- 2026-10-09T09:22:37-07:00: Achievements: Added Comfort Edition achievement unlock tracking, local queueing, link-token sync controls, repeat-popup control, and Challenge Mode controls in Global Options.
- 2026-10-09T09:22:37-07:00: Achievements: Added Operation Stealth achievement event watchers and catalog/rule support for Comfort Edition achievement unlocks.
- 2026-10-09T09:22:37-07:00: UI: Updated bundled themes and embedded fallback theme data so the Global Options Achievements tab is available across shipped themes.
- 2026-10-09T09:22:37-07:00: Docs: Added Comfort Edition achievement support-pack install directions and example catalog documentation; internal decompiled atlas files remain local-only and ignored.
- 2026-10-09T09:22:37-07:00: UI: Clarified that ultra-wide window layout places the ScummVM window only; Fit to window and aspect correction still control game-image scaling.
- 2026-10-09T09:22:37-07:00: Patch: Clarified SCI high-quality video scaling text and documented that SCI AVI fitting is tied to `enable_hq_video` while other SCI video paths keep their own sizing.
- 2026-10-09T01:58:00-07:00: UI: Added a per-game master `Enable cheats` gate to the Cheats tab; Challenge Mode keeps individual cheat selections visible but inactive, and enabling cheats requires confirmation because it disables Challenge Mode and challenge/l33t credit.
- 2026-10-09T01:29:15-07:00: Achievements: Added `ce-achievements.dat` loading for the Comfort Edition achievement metadata and icon pack so website-downloaded updates can be installed in ScummVM's extra path.
- 2026-10-04T16:08:00-07:00: Release: Verified the Windows Release x64 build with the Deja Vu Macintosh patches and launcher Cheats tab wiring.
- 2026-10-04T14:21:01-07:00: Cheat: Added `Mugger won't kill` for Deja Vu Macintosh to keep the mugger encounter active while preventing repeated punches from advancing the mugger counter into the death branch.
- 2026-10-04T13:54:28-07:00: Cheat: Added `Unlimited inventory` for Deja Vu Macintosh to allow moves into the trench coat when only the normal capacity check would reject them.
- 2026-10-04T13:34:00-07:00: Cheat: Added `No alligators` for Deja Vu Macintosh to prevent the random sewer alligator encounter from spawning.
- 2026-10-04T13:34:00-07:00: Cheat: Added `Unlimited ammo` for Deja Vu Macintosh so gunshots keep their loaded cartridge while preserving the normal shot handling.
- 2026-10-04T12:55:42-07:00: Patch: Fixed Deja Vu Macintosh save loading so restored console history opens at the current bottom state instead of requiring `Click to continue` through the whole transcript.
- 2026-10-04T12:38:09-07:00: Cheat: Added `Rig slot machine` for Deja Vu Macintosh to redirect the first-pull loser script and force the slot machine roll down the existing jackpot branch.
- 2026-10-04T11:59:05-07:00: Cheat: Added `Freeze police timer` for Deja Vu Macintosh to prevent the police arrest timer from reaching the game-over state.
- 2026-10-04T11:40:46-07:00: Patch: Fixed Deja Vu Macintosh `Click to continue` paging so long intro text starts at the first hidden line instead of skipping ahead.
- 2026-10-04T11:40:46-07:00: Patch: Fixed a Deja Vu Macintosh startup crash caused by decoding the raw title resource with the wrong image path.
- 2026-10-04T11:40:46-07:00: Patch: Fixed Deja Vu Macintosh title-screen loading from raw resource-fork data.
- 2026-10-04T11:40:46-07:00: Patch: Added Deja Vu Macintosh filename fallbacks for extracted installs that use plain ASCII names instead of the original accented resource filenames.
- 2026-10-04T11:40:46-07:00: Patch: Added detection for the 1993 Macintosh rerelease of Deja Vu: A Nightmare Comes True.
- 2026-10-04T08:37:04-07:00: UI: Filtered Operation Stealth platform-specific patch options so Amiga text cleanup, Amiga final countdown, Atari ST final room, and European VGA jetski patches only appear on their matching detected versions.
- 2026-10-04T08:20:27-07:00: UI: Limited `Freeze final countdown` to Amiga Operation Stealth entries, matching the cheat's Amiga-only runtime behavior.
- 2026-10-04T08:13:13-07:00: Patch: Added `Patch: Atari ST final room` for Operation Stealth to ignore an invalid `SALLE59.REL` object-table load that corrupted Dr. Why, razor, and cigarette state.
- 2026-10-04T00:48:16-07:00: Patch: Restored music and sound effects for Atari ST Operation Stealth installs that use `MIDI.ON` and H32 sound resources.
- 2026-10-04T00:19:17-07:00: Cheat: Added `Freeze final countdown` for Operation Stealth to prevent the Amiga final timed escape sequence from expiring.
- 2026-10-04T00:19:17-07:00: Patch: Added `Patch: Amiga text cleanup` for Operation Stealth to hide Amiga inline text layout codes and fix known mixed-language English text leftovers.
- 2026-10-04T00:19:17-07:00: Cheat: Added Operation Stealth cheat options for the DOS 256-color and Amiga releases.
- 2026-10-03T20:22:01-07:00: Cheat: Added `Disable rat maze darkness` for Operation Stealth to remove the rat maze darkness overlay while preserving normal movement and collision.
- 2026-10-03T20:22:01-07:00: Patch: Enabled the Operation Stealth European VGA jetski sequence patch by default and limited it to the European DOS VGA/256-color version.
- 2026-10-03T20:22:01-07:00: Patch: Retired stale Operation Stealth European VGA dock scripts before the jetski minigame so duplicate dock actors do not corrupt the ocean sequence.
- 2026-10-03T20:22:01-07:00: Patch: Added `Patch: EU 256-color/VGA jetski sequence` for the European DOS VGA/256-color release of Operation Stealth.
- 2026-10-03T15:34:57-07:00: Release: Kept game data out of release archives; users must provide their own supported game files.
- 2026-10-03T15:34:57-07:00: Release: Added release archives containing the executable, required runtime DLLs, ScummVM data files, bundled dependency license notices, Comfort Edition README, upstream ScummVM README, build manifest, and SHA-256 checksum.
- 2026-10-03T15:34:57-07:00: Release: Added tagged GitHub Release publishing for Windows x64 portable builds.
- 2026-10-03T14:46:21-07:00: UI: Added `Right two-thirds` and `Left two-thirds` windowed layout options.
- 2026-10-03T14:32:11-07:00: Cheat: Added `Disable shark collision` for Operation Stealth so the large underwater shark swims through the player without triggering the death sequence.
- 2026-10-03T14:32:11-07:00: Cheat: Added `Freeze jetski energy` for Operation Stealth to prevent the jetski energy meter from depleting during jetski minigames.
- 2026-10-03T14:32:11-07:00: Cheat: Added `Accept any color code` for Operation Stealth so the color copy-protection screen plays normally while any selected colors count as accepted.
- 2026-10-03T14:32:11-07:00: Cheat: Added `Disable guard detection` for Operation Stealth to prevent guard and labyrinth failure scripts from killing the player.
- 2026-10-03T14:32:11-07:00: UI: Updated bundled themes so the Cheats tab has matching layout entries.
- 2026-10-03T14:32:11-07:00: UI: Marked cheat options separately from ordinary engine options so gameplay cheats no longer appear on the main Game tab.
- 2026-10-03T14:32:11-07:00: UI: Added a separate Cheats tab to the launcher game-options dialog and the in-game options dialog.
- 2026-10-02T10:17:45-07:00: Patch: Left DOS SEQ playback unchanged so videos with baked-in letterbox bars keep their original presentation.
- 2026-10-02T10:17:45-07:00: Patch: Updated SCI AVI playback so `enable_hq_video` scales AVI videos to fill the game window vertically while preserving aspect ratio.
- 2026-10-02T10:14:12-07:00: Cheat: Added `Strong punches` to increase damage dealt to the opponent during boxing damage scripts.
- 2026-10-02T10:14:12-07:00: Cheat: Added `Invincible Indy` to prevent Indy health loss during boxing damage scripts.
- 2026-10-02T10:14:12-07:00: Cheat: Added Indiana Jones and the Last Crusade game-specific boxing cheat options.
- 2026-10-02T10:14:12-07:00: UI: Added SDL desktop window layout options for ultra-wide displays, including supporting option handling, window placement logic, documentation, and packaging metadata.
