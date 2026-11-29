# Atari ST AGI VERSION 1.0 â€” final technical qualification

The reconstruction is technically qualified within the finite functional
contracts recorded by WP1â€“WP9. Every original command and condition has a current
behavioral contract and evidence disposition. This is not an exhaustive claim
about every script path, historical machine state or complete game playthrough.
The owner subsequently completed the game,confirmed the swimming fix and
explicitly authorized stable detection for this pinned Atari ST entry. The
owner-facing Test installation includes the verified fixes. Historical receipts
below retain their original status and hashes; release,merge and push remain
separate owner decisions.

## Exact target and candidate

| Item | Identity |
|---|---|
| Original | King's Quest II Atari ST VERSION 1.0, audited KQ.PRG |
| Original SHA-256 | `7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e` |
| Committed AGI implementation and final fixture source | `ea51526c43d` |
| Infrastructure/reproduction acceptance | `65d57753f09` |
| Tested Windows x64 executable SHA-256 | `a37dc7a378e979dafec21b677c3668627a8c75bc0e600d371300bb0b1409568a` |
| Private executable | `validation/atarist-reconstruction-20261127/runtime/vm-final.exe` beneath workspace root |
| Private final identity audit | `validation/atarist-reconstruction-20261127/integrated-final-qualification/summary.json` |

The required clean environment script built the candidate with zero warnings
and errors. Committed AGI source matches the tested implementation. The shared
working tree contains unrelated owner changes, which were preserved: this is not
a claim that the entire executable came from a pristine Git tree. Exact binary
hashes identify the tested artifacts. Older receipts retain their own candidate
identities; no historical result is relabeled as a fresh run of this executable.

## Accepted functional scope

| Package | Acceptance artifact | Coverage |
|---|---|---|
| WP1 #296 | [Infrastructure](AGI-ATARIST-WP1-ACCEPTANCE.json) | 14 requirements; original CPU/static/full-system adapters, compiled fixtures, provenance and reproducibility |
| WP2 #297 | [Movement](AGI-ATARIST-WP2-ACCEPTANCE.json) | 21 requirements; complete frames, collision, scheduling, room and restore continuation |
| WP3 #298 | [Parser](AGI-ATARIST-WP3-ACCEPTANCE.json) | 10 requirements; dictionary, original editor capacity, parser and said semantics |
| WP4 #299 | [VM](AGI-ATARIST-WP4-ACCEPTANCE.json) | 16 requirements and [102 dispatch dispositions](AGI-ATARIST-DISPATCH-ACCEPTANCE.json) |
| WP5 #300 | [Graphics](AGI-ATARIST-WP5-ACCEPTANCE.json) | 14 requirements; every readable picture/view/cel, priority and sprite composition |
| WP6 #301 | [Input/text/UI](AGI-ATARIST-WP6-ACCEPTANCE.json) | 18 requirements; keyboard, joystick, controllers, font/text, modal UI and cursor behavior |
| WP7 #302 | [Clock/audio/RNG](AGI-ATARIST-WP7-ACCEPTANCE.json) | 16 requirements; original-derived timing, sound driver/manager, RNG and lifecycle |
| WP8 #303 | [Resources/persistence](AGI-ATARIST-WP8-ACCEPTANCE.json) | 16 requirements; disk/resource bodies, logic decode/cache, native saves and lifecycle |
| WP9 #304 | [Integrated qualification](AGI-ATARIST-WP9-ACCEPTANCE.json) | Final reconciliation, current binary runs, broader regressions and owner handoff |

The ledger preserves original verification separately from actual compiled CE
equivalence. Static dispatch presence and authored call-site counts do not imply
every call site was dynamically visited. Per-finding helper boundaries, exact
hashes, baseline failures and rejected/incomplete attempts remain recorded.

Principal original/compiled corpora include all 101 pictures/202 planes,
186 views/946 cels, 437 valid raw resource bodies and 123 decoded logics;
196,608 finite RNG comparisons; all 27 sounds/108 cold scenarios/8,172 register
writes and 18 warm sequences; 7,372 scalar, 14,520 condition-flow and 13,520
marker-scan comparisons; 1,694 complete programs; actual VM/movement/terrain,
notification and scheduler-reentry frames; and the finite parser, text, UI,
geometry, alias and persistence matrices. Consult each matrix for exact scope,
candidate identity and intentional differences rather than summing overlapping
checks into a misleading total.

## Fresh final executable results

All seven final receipts identify the executable above, directly or through
their native process transcript. The evidence-binding audit verifies their
identities and PASS dispositions.

- Full unskipped title/intro/hat animation and original-derived complete sound0
  YM register trace; settled original beach target and object identities.
- Native F2 recall, F5 save, F7 restore, F9 restart dialogs, real periodic
  autosave, manual slot0 rejection, manual saves and cold restores.
- Modern chooser protection for empty and occupied slot0; writable slot1.
- Chapel route, complete `open door` echo, held page, ignored Space and Enter
  acknowledgement, with prompt restoration.
- Monastery bell route, authored animation/sound and save/load continuation;
  measured half-swing **2.93300297 seconds**.
- DOS AGI v2 KQ2 movement and save/load; native format11 preserved.
- Fifteen actual position/flag commands, **1,350 state comparisons**, no differences.

The final broader run passes **475 CxxTest cases in debug and release**, plus
**4 CE and 62 Snatcher tests**. The immediately preceding fixture candidate also
passes 1,024 object readbacks, five resource load/discard sequences and actual
authored quit with clean exit0; its exact hash remains in F72/F73. WP7's prior
candidate retains its exact audio/RNG/cadence/pause receipts. Final builds add
bounded fixtures only after that production correction.

The periodic-save regression now closes its legitimate periodic writer before
testing immutable bytes around a rejected manual save. This removes a competing
writer from the assertion, without changing storage or weakening slot policy.
An initial hash-race attempt, a missing-Pillow import, original cache setup
assumptions, a fixture byte-guard rejection and a launcher-return assumption are
retained as excluded harness attempts. They are not hidden engine passes or
demonstrated engine defects.

## Explicit boundaries for owner acceptance

1. This scope is the pinned original ST1.0 executable and supplied readable
   resources. Later ST interpreters and other TOS/country/video configurations
   are not inferred. No complete playthrough or every-path coverage is claimed.
2. Native monotonic timing, audio buffering, entropy and normalized host input
   replace hardware behavior. Cadence has explicit scheduler/phase tolerance;
   physical joystick/audio-device configuration and mixer-unavailable behavior
   have no universal manual acceptance claim.
3. Original sound register programming, completion and useful original PCM
   sanity are qualified. Native analog waveform equality is not claimed.
   Playback phase is not serialized; native pending completion remains coherent
   so scripts can restart sounds. Authored bell/save continuation passes.
4. Supply the audited original English font sidecar for the measured glyph/raster
   equivalence. The readable fallback font and existing CE UI arrow are explicit
   differences; no universal font/TOS equivalence is claimed.
5. Native keyed caches, safe resource errors and platform shutdown replace
   original arena pointers, free-memory estimates, floppy/protection and TOS
   vector handling. Original disk-save import/formatting is outside the native
   save contract. Resource data remains unchanged.
6. Unsafe historical memory access is not reproduced. Numeric Escape safely
   cancels; impossible relocation terminates deterministically; invalid geometry
   clips within host memory; unsafe signed object-index aliases are excluded.
   These follow the owner's safe-native-equivalent assignment.
7. CE portable storage, native formats/legacy upgrades, protected autosave slot0,
   modern choosers, scaling and F2/F5/F7/F9 shortcuts are preserved intentional
   enhancements. Owner profiles, saves and both stable installations are intact.

No known unresolved functional contract remains within these recorded technical
acceptance matrices. Final experiential acceptance and any detection promotion
remain owner decisions under parent #34. No promotion or release is implied.

## Tracking readback

All nine children #296–#304 were read back closed/completed. Final WP9 comment
7249600272 and the parent body match the submitted text exactly; parent #34
is open. WP1 comment7249573154,WP4 comment7249532575 andWP7 comment7249366626
also have verified readbacks. Technical closure does not imply owner acceptance.


## Owner follow-up: Play Session ownership correction (F75)

Owner testing exposed an integration gap missed by the original final suite:
AGI overrides did not call the shared save/session metadata hooks. Consequently
original-dialog and API saves were untracked even with a selected session. This
was a defect, not an intentional difference. The selected-session regression
reproduces both missing sidecars on the prior a37dc7 candidate.

The correction invokes shared ownership hooks only after successful original
and API saves/restores. Candidate
`86036acea1b5054d3352d80ae11798eeb65b3b81ae3ee4143d8034046531270a`
passes original/API ownership, chooser metadata, cross-session restores,
legacy untracked restore clearing, periodic autosave ownership, reserved slot0,
F2/F5/F7/F9/cold restores, modern chooser and DOS11 regressions. Clean release
build has zero warnings/errors. Previous broader receipts keep their older
identities; no payload or slot-policy change was made.

The existing owner Test executable was updated in place. Missing sidecars for
`kq2-st.000` and `kq2-st.001` were attached to the already selected KQ2 Session1
using the canonical shared metadata schema. Both raw save hashes, the profile,
registry and all other existing Test files were verified unchanged. Previous
executable and save copies are retained privately. Release remains unchanged.


## Owner follow-up: dormant ocean wave animation (F76)

The F12 dump and preceding autosave identify a newly covered cross-room VM
integration gap. Beach22 -> swimming -> ocean15 leaves wave object28 dormant
with view62 unloaded. Shared logic152 can still issue end.of.loop to that object.
Original05d4/061c call internal6ec8/6f42,using retained loop bytes;CE used checked
setCel and terminated. The owner-save replay reproduces the exact failure on
86036acea1b5054d3352d80ae11798eeb65b3b81ae3ee4143d8034046531270a.

The exactST correction keeps dormant logical start-cel/cycle/flag/notification
state without dereferencing freed host view metadata. Prior dormant geometry
is retained safely until actual set.view reconstructs it. Visible/loaded object
checks remain unchanged;there is no forced stale view reload. This is an explicit
safe native boundary,not equivalence to arbitrary overwritten arena bytes.

Candidate380d0c3c17f359103c9e4f05ba80ba609b49634ab3a18fd624193f5f68df9ab9
passes24 original/compiled dormant command states (no original helper stubs,
controlled equal-size cels),320 loaded scheduler cases/2560 exact frames,the
owner-save swim/ocean continuation90cycles and return to shore with view62
rebuilt/drawn,Play Session ownership/restore/autosave and DOS11 regression.
Clean release has zero warnings/errors. Earlier broader receipts keep their
original hashes. Reusable tools:agi_atarist_dormant_cycle.py and
test_kq2_atarist_swim.py;the latter requires the private pinned beach22 autosave.

The existing Test executable was updated in place after these checks. Every
other existing Test file,including profile,saves and session sidecars,was hashed
unchanged. Previous executable,F12 JSON/PNG/log and owner autosave are preserved
privately. Release remains unchanged.


## Owner-approved stable detection

The owner reports a completed playthrough,with the swimming issue corrected,and
explicitly requests removal of the unstable tag. The pinned early KQ2 Atari ST
entry now has `ADGF_NO_FLAGS` and version label `1.0 (extracted disks)`.
This promotion does not generalize to other Atari ST interpreters. Required and
optional runtime files are documented in [the file list](AGI-ATARIST-FILES.md).
Historical experimental labels and candidate receipts remain provenance.

Stable-detection candidate SHA256
`98f179968d460e334da8b3365f8820fe3ecdaf932fda1500edf8fc82e118f4fb`
passes a native launch to playable beach/save-load availability using only the
two required images and the compiled fallback font. Clean build zero warnings/
errors. Test updated in place;only its executable and stale detection extra/description
metadata changed. All saves/session data and other preferences verified unchanged;release
unchanged. Previous qualification/regression receipts retain their own hashes.


## Direct original STX support (F77)

The original canonical A/B STX pair is now a stable detection entry. Both names,
standard5000-byte MD5 fingerprints and365328-byte sizes are required. STX is not
added to generic DOS fallback. The earlyST loader reads only the two files named
by its matched descriptor,so extra images cannot override the fingerprinted
pair. Existing IMG support remains. See [runtime files](AGI-ATARIST-FILES.md).

The audited sector-only Pasti3 layout is decoded once into owned in-memory disk
streams. Directory,resource,dictionary and inventory reads share these streams.
No disk conversion,generated IMG,cache or asset writes occur. This does not add
general fuzzy/protection STX emulation or ZIP launching. The source dump's omitted
unused last track is padded exactly as in the validated extractor;no valid game
resource refers there.

Final candidate `d771db05e1757fe9eefcb7cb8650ae69e5bd36a3c669467f581af7a0b6f3432e`
passes all437 original-derived raw resource comparisons through STX and another
437 through IMG,with zero differences. Native STX-only parser/tracked save/load,
foreign-image exclusion,missing/mismatched pair detection,and malformed later
track rejection on each disk pass. Full unskipped intro/original-derived YM,
existing IMG-save cold restore/swim/ocean/shore continuation,DOS11 and475 debug/
release+4CE+62Snatcher pass. Clean final build zero warnings/errors.

A pre-fix STX-only detection failure is retained. First candidate12ac resource/
intro receipts keep their own identity;an early malformed test raced engine init
and is explicitly incomplete. Final rejection checks wait for loader diagnostics.
`test_kq2_atarist_stx.py` reproduces the native cases;the original corpus runner
accepts `--reference-game` for a private raw reference while launching STX.

The existing owner Test executable is updated and tested with STX. All other
existing Test files,including configured paths,profile,saves and session sidecars,
were hashed unchanged. Source STX bytes and release installation remain unchanged.
