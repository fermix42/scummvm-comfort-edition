# Pending CE release notes

This is the authoritative ledger of approved, committed unreleased changes.
Each authorized feature/fix commit includes a corresponding ledger update;
related commits may update one coherent entry. Classify purely internal changes
explicitly where no user-facing note is warranted. No development version bump.
Reconcile against the actual source at official release preparation; prepare
numbered notes and matching CE-RELEASE.json. Clear only entries actually
published, only after successful publication. Preserve historical final notes.

## Published baseline

Latest official release verified read-only on November 29, 2026:
[v0.1.11](https://github.com/fermix42/scummvm-comfort-edition/releases/tag/v0.1.11),
published 2026-11-29 05:55:05 UTC (November 28, 22:55:05 America/Phoenix).
Annotated tag object: `4cbc92f268545002fb0cbec10089c31ffbdbd831`.
Peeled source: `5fde0ef659f2daea49eded50b94bdc4a4a504645`.
Release scope: accumulated committed changes after v0.1.11 on main.
Historical checkpoints below are not an exhaustive commit inventory; resolve
the final source commit during official release preparation.
Entries below record the committed integration scope, not a new release request
or a claim of exhaustive platform/title compatibility. Recheck approval and
source scope if the intended release source differs.

## Player-visible changes

- Distribute the CE Amiga Classic Topaz 8 font and normal pointer through
  versioned Amiga members of macventure.dat. Preserve their accepted pixels
  and metrics and every existing Macintosh member. Include reproducible source
  generation, stale/corrupt-data diagnostics and package/deployment checks.
  Original game resources and Macintosh rendering remain unchanged.

- Remove experimental designations from Snatcher and Gooka, the unstable
  detection flags from all four Amiga MacVenture games, and testing flags
  from Macintosh MacVenture releases and demos, by owner direction.
  Preserve supported editions, detection identities, language/game options,
  demo flags and existing compatibility limitations. Apple IIgs status is unchanged.

- Blue's Treasure Hunt (English Windows): support a complete two-disc
  installation as one launcher entry, with automatic internal disc changes
  in both directions and preserved player/progress/Play Session identity.
  Add CE manual saves in slots 1–99, protected Autosave slot 0, safe periodic
  autosaving and cross-disc restoration, including cold starts. Preserve
  supported existing snapshots and native player/progress files; provide a
  conflict-safe migration helper for previous separate-disc targets and
  retain recovery data when writes or transitions fail. The owner confirmed
  full playability, saving/loading in each hunt and automatic CD swapping
  on December 13, 2026 ([issue #2](https://github.com/fermix42/scummvm-comfort-edition/issues/2)).
  Macintosh and other media revisions remain unqualified. Original game data
  is required and is not bundled. Accepted for the next release; not yet
  released.

Internal engineering: require zero unreviewed compiler warnings. Record the four
owner-accepted Snatcher vendor diagnostics with revision/source context guards;
classify canonical Windows and manual Release candidate logs, and report absent
warnings without automatically failing. Add regression coverage and clarify the
existing Nuked CRLF import versus original upstream LF hashes. Vendor sources,
licenses, compiler settings and player behavior are unchanged. No player-facing
release note is required.

Internal engineering: reconcile consolidated development and published main
through a normal merge preserving both histories. Adopt commit-message checks
prospectively from the standards introduction while checking the entire source
delta. Keep ordinary development and publication on one main-tracking lineage.
Record the reviewed Amiga archive-unmount call in the storage-site inventory;
it removes an in-memory search registration and performs no filesystem write.
No player-facing behavior change, release, version bump or deployment.

Internal test maintenance: restore committed MacVenture dispatch, input-wait,
world-contract and sampled-sound probes against current production interfaces.
Cover ending/non-ending dispatch, host quit requests, retained frames and
Macintosh guards. Reuse production predicates, queue identifiers and parent
validation; remove a stale decoder extraction delimiter. Production engine
behavior is unchanged. No player-facing release note is required.

Release source must contain each entry's implementation before publishing it.

- Macintosh MacVenture: improve the existing four games' application/About
  presentation, window and inventory interaction, text/command handling, sound,
  completion certificates and restoration of additional interface state. Preserve
  the owner's completed gameplay acceptance; this is improved existing support.
- Shared save chooser: retain visible, locked occupied slots belonging to other
  Play Sessions when saving. Enforce protected/reserved slots for list, grid and
  keyboard activation. This is separate from the v0.1.11 initial Load-row fix.

- MacVenture: add original-data Amiga support for Deja Vu, Deja Vu II,
  Shadowgate and Uninvited, including native-style windows, commands, text
  paging, audio, menus, save/restore and printable completion certificates.
  The owner completed all four Amiga games and approved committing the work
  on December 13, 2026. Retain the accepted Macintosh implementation through
  explicit platform dispatch. Amiga Deja Vu deliberately advances one page
  per complete mouse or key gesture; explicit ending pauses retain the final
  page before certificate presentation. Add opt-in Amiga turn counters,
  Shadowgate's eternal starting torch and Uninvited's disabled possession
  timer. These changes are unreleased; original game data is not bundled.
The Macintosh SCI and SQ5 recovery implementations below are present in the
reconciled main history. Their documented compatibility limits remain applicable.


- Early Macintosh SCI: restore coherent Hoyle I interpreter selection, physical
  cel/saved-map coordinates, bounded vector lines and monochrome resources;
  expose color/monochrome game options and restore application frame, menus,
  commands, editing, inventory layering and native Mac0 music selection. Preserve
  the exercised Hoyle I/II and Space Quest III functional scope and documented
  compatibility limits rather than claiming every Macintosh title is qualified.
- Macintosh SCI16 music options: expose Authentic, Enhanced and Enhanced Stereo
  native modes, preserving automatic defaults and existing configuration behavior.
- Eye of the Beholder II: fix original Amiga save import detection, ignore unused
  level-state bits and restore the current map before converting the save.
  Native import and cold-load checks pass on Amiga, DOS, PC-98 and FM Towns;
  the owner confirmed the Amiga import fix in the CE test build (issue #19).
- Macintosh SCI save/restore: apply CE's reserved-autosave/manual-slot contract,
  improve the native save chooser and retain non-destructive cold restores.
- Macintosh resource handling: clarify ownership and bound monochrome resource
  reads to reject malformed/truncated input safely.
- Space Quest V: guard Battle Cruiser probe recovery by the current turn so stale
  recovery input cannot affect later probe interactions.
- Snatcher: clarify resource lifetime through scoped ownership and initialize
  inactive scene/encounter storage while retaining save and timing compatibility.
- The Big Red Adventure (DOS and Amiga): implement CE snapshot saving and
  loading through the game menu and shared chooser, including safe periodic
  autosaves in slot 0, manual slots 1–99, metadata and play-session ownership.
  Preserve legacy manual slot-zero snapshots and reject malformed snapshots.
  Correct animation pacing, keep the cursor responsive between script ticks,
  stabilize equal-depth dialogue drawing and correct opening balloon text color.
  Native save/restore and chooser qualification covers the opening and first
  playable room; this does not establish full-game or original-save compatibility.

## Meaningful engineering improvements

- MacVenture validation: add focused native and component regressions for Amiga
  input, paging, rendering, audio, saves, certificates and cheat boundaries.
  Distinguish project window headers from direct Win32 dependencies in the
  standards checker. These are internal engineering changes with no additional
  player-facing option.

- Establish permanent CE contributor, code-quality, portability, licensing and
  truthful-assistance conventions with focused changed-line/commit checks.
- Retain lightweight automatic standards/storage CI; full Windows compilation
  becomes manual-only, independent of ordinary test-build updates.
- Validate generated Snatcher STL exception policy, support isolated verification
  and analysis, and document reviewed dependency/concurrency boundaries.

## Accepted policy reconciliation

- Clarify permitted administrative progress, CE implementation, build and
  sanitized native-test reporting when private research informs the work.
  Require statement-specific publication objections while preserving private
  materials, substantive reference findings and automatic review controls.
  Internal contributor policy only; no separate player release-note bullet.
- Preserve the owner test-build iteration workflow, require approval for ordinary
  commits and keep official-release initiation explicit; maintain this unreleased
  ledger and synchronize both installations after official publication.
- Keep historical records as evidence under current authority and use private
  workspace settings for machine-specific build/deployment locations.
- Verify program deployment against real published package manifests while
  preserving independent personal state; validate the required formatter version
  and retain immutable release artifact checks.

- Use one immutable-source Windows Release candidate workflow, short-lived
  artifacts and stable dependency caches; retain automatic lightweight checks
  without requiring hosted compilation for normal development.

## Internal-only classification (no separate player release-note bullet)

The remaining committed changes in the range below are formatting/readability,
explicit unsigned comparisons, include/header hygiene, verified license/provenance
notices, Gooka manifest reconciliation, native diagnostic/validation hooks,
formatter pin/checker fixes, regression fixtures and evidence documentation.
They are covered by the engineering entries where meaningful and do not imply
new gameplay behavior or new platform qualification.

## Reconciliation inventory

All committed subjects in the baseline range are retained here to make grouped
coverage inspectable. A commit records integration, not a substitute for owner
release authorization. Uncommitted Mohawk/ThinkQuick development and this pending
unfinished work are excluded from release entries. The accepted policy/tooling
correction is covered by the engineering entries below as its commits are made. No unfinished feature is promoted by this ledger repair.

```text
d652119508a Reconcile Gooka import manifest with CE save policy
9379ff94638 SCI: select coherent SCI0 profile for Macintosh Hoyle I
3f4e4fd91e3 SCI: keep early Macintosh cels and saved maps in physical coordinates
7740482f145 CE: add bounded SCI gameplay and mixer qualification hooks
6ce3b2652aa SCI: prefer the Mac0 synthesizer for early Macintosh auto audio
019726c5e35 SCI: add resource-backed early Macintosh monochrome rendering
e8d156a6cad SCI: bound early Macintosh vector line footprints
1f3b54c7ebb DOC: summarize bounded Macintosh SCI candidate qualification
8a074dfd6e8 SCI: complete Macintosh functional qualification and integration handoff
1bbf033f46c SCI: expose early Macintosh monochrome in game options
b6b78313ca3 SCI: restore early Macintosh application presentation and commands
04a30d46bfc SCI: qualify Macintosh application UI and document owner review
c1904d14d2c SCI: keep Macintosh inventory decorations below foreground windows
ae50611184b SCI: enforce Macintosh SCI0 save policy and verify native persistence
84f1146df26 DEVTOOLS: Adopt CE engineering standards
dfcb3691e35 DEVTOOLS: Check new header guards
778e4ee7ca7 SNATCHER: Format timing state codec
70bfa977d5e NOX: Format save slot policy
161f35a9240 BACKENDS: Format mouse bounds checks
26187a747e1 DEVTOOLS: Preserve formatter include order
f0a0b6c7339 SNATCHER: Apply upstream source formatting
00823840a39 NOX: Apply upstream source formatting
633ee676fac SNATCHER: Clarify archive declarations
def097d5256 SNATCHER: Make unsigned comparisons explicit
d33da1034f8 BACKENDS: Format CE changed ranges
c2eed52e37f COMMON: Format CE changed ranges
fd47894f72e GUI: Format CE changed ranges
ab4759a78f1 SCI: Format CE changed ranges
578f37491c4 AGI: Format CE changed ranges
a8dda1960ec ENGINES: Format CE changed ranges
a5befcf2747 GRAPHICS: Format CE changed ranges
6d2f0e0de05 DEVTOOLS: Format CE changed ranges
f8cdc6abc47 TEST: Format CE changed ranges
82e720d46ee BASE: Format CE changed ranges
a90df63c55b DOC: Record CE engineering audit results
f54d30daf91 DOC: Record final standards verification
6c973e116d6 DEVTOOLS: Configure Snatcher STL exception mode
bfdf4baa54b SNATCHER: Adopt scoped resource ownership
318790c9d2a SNATCHER: Initialize inactive table storage
bdff2d574dd ALL: Restore verified license notices
f6adaaae20f AGI: Guard native fidelity fixture headers
0f00fb3c785 DEVTOOLS: Respect upstream test conventions
c75c7ddc6b2 BUILD: Add isolated compliance verification
cab3cfa53c0 DOC: Record reviewed dependency boundaries
cb037aa8c86 SCI: Declare Macintosh helper dependencies
7a678b8af78 BUILD: Validate existing verification mapping
609fbcdc2fb DEVTOOLS: Accept the established SDL prefix
10409343e69 DOC: Reconcile engineering compliance review
414a001ad25 SCI: Record generated TTE table provenance
e3d15dcdc1d CI: Pin the adopted formatter version
4237bd818d8 DOC: Complete engineering standards integration
d4f89a6ea7e SCI: Clarify Macintosh resource ownership
845ef6cfffa SCI: Bound Macintosh monochrome resource reads
c6d0f92722a SCI: Guard SQ5 probe recovery by turn
eabbc1a3c64 SCI: Expose native Macintosh music modes
ee11356b403 CI: Make full Windows builds opt-in
```

## Internal release infrastructure

- Keep hosted vcpkg tooling outside the source checkout and check immutable
  source cleanliness after dependencies, before compilation and before
  packaging. Bounded status diagnostics expose unexpected generated files.
  No player-facing change or compiler/build configuration change.
