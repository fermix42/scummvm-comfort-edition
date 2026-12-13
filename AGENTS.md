# Codex Notes

## Permanent CE engineering standards

Every session, agent and delegated task must read and follow
[CE development standards](doc/ce-development/STANDARDS.md). Use upstream coding,
formatting, naming, portability and subsystem commit conventions. Run the documented
changed-line check before committing; review rules that tools cannot prove.
Keep cleanup coherent and preserve compatibility. CE permits AI-assisted and
autonomous work with truthful provenance. Follow the standing
[publication policy](doc/ce-development/GITHUB-PUBLICATION-POLICY.md), including
sections 1 and 5 on permitted engineering reporting and review. Keep private
research materials, substantive reference findings and
local paths out of public updates unless specifically authorized under that
policy. All existing instructions below remain in force.

Require zero unreviewed compiler warnings under the permanent
[warning policy and individual reviews](doc/ce-development/COMPILER-WARNINGS.md).
Investigate new or changed diagnostics; counts alone do not establish acceptance.
Vendor revisions and relevant source changes invalidate prior acceptance.
Report disappearing warnings without automatically failing a build. Do not
suppress warnings, weaken compiler settings or modify vendor source to pass.

## Policy authority and workflow

This file is authoritative for CE development workflow, approval and release
initiation. Workspace AGENTS.md supplies the local environment and fixed paths.
[STANDARDS.md](doc/ce-development/STANDARDS.md) governs engineering quality;
[PUBLICATION.md](doc/ce-release/PUBLICATION.md) governs official release mechanics;
[GITHUB-PUBLICATION-POLICY.md](doc/ce-development/GITHUB-PUBLICATION-POLICY.md)
governs public/private boundaries; the workspace policy entry point forwards here.
Historical plans, acceptance records and earlier scoped authorizations are
historical evidence, not active workflow or commit/deployment authority. Current
subsystem fidelity, save compatibility, storage and licensing requirements remain
in force. Historical branch names, completed gates and blob audits are not
universal development prerequisites. New owner instructions take precedence.

### Requested development and feedback

Implement requested features/fixes using CE engineering and architectural
standards. Compile locally, check changed code and run focused automated
validation appropriate to the change. Incremental compilation through the
workspace clean-environment wrapper is normal; clean environment does not mean
full rebuild. Use a complete clean rebuild only when technically justified or
for release validation. Documentation-only work needs focused checks, not an
application rebuild. Refresh the existing test installation using
[DEPLOYMENT.md](doc/ce-development/DEPLOYMENT.md); leave the release installation
untouched. Report what changed, validation and what the owner should test.
The fixed test build remains the primary means of personal owner evaluation.
Apply feedback, rebuild, validate and refresh it until the owner is satisfied.
Do not add confirmation gates, hosted CI dependencies, exhaustive qualification
campaigns or release administration between routine development iterations.

### Authorized commits and pushes

The authoritative consolidated development checkout tracks `origin/main`.
Ordinary completed development uses this unified history. Before an authorized
push, fetch origin, inspect outgoing commits and the cumulative source diff,
review newly reachable history under the publication policy, and reconcile
remote changes through normal ancestry-preserving integration. Push normally;
never reconstruct an independent publication history for ordinary development.

Separate feature branches are appropriate for scoped parallel or incomplete
work. Integrate their ancestry into main and reconcile the authoritative
checkout after publication. Equivalent patches or a closed pull request do not
establish synchronization. A special publication boundary must have an explicit
handoff and reconciliation plan; do not silently leave development and public
histories diverged. Preserve unrelated working files and historical refs.
Verify the authoritative branch and `origin/main` have zero commits ahead and
behind after publication. These requirements add no routine pull-request,
release, deployment or owner-approval gate.

Owner-authored CE development does not routinely require pull requests. Use the
established local development, testing, authorized commit and official-release
workflow. Pull requests remain appropriate for external contributions or
specifically authorized branch integrations. This adds no mandatory approval or
review process.

Do not commit without current owner authorization. When authorized, perform
appropriate final local checks, update the authoritative unreleased ledger
[doc/ce-release/PENDING.md](doc/ce-release/PENDING.md) and commit only the approved
changes. Every authorized feature/fix commit includes its corresponding note
update; related implementation commits may share one coherent entry and update
its coverage. Explicitly classify purely internal changes needing no user-facing
note. Update relevant GitHub issues within the publication policy. An ordinary
commit request authorizes neither a push nor a release. Pushes otherwise require
separate owner authorization. Multiple approved changes may accumulate; do not
increment the official version during ordinary development.

### Explicit official releases

Only an explicit official-release request initiates an official release. That
request authorizes normal release metadata commits, release-related pushes,
version tagging, validation, publication and synchronization of both existing
installations for the approved accumulated scope. Review accumulated commits and
pending notes, prepare final numbered notes and matching CE-RELEASE.json, and
complete PUBLICATION.md. Automatically calculate, record and verify the source
commit and executable/ZIP SHA256 identities. Do not ask for redundant acceptance
of those identities when the candidate is in scope and passes validation.
Stop for material discrepancies, failed required validation, conflicting release
identities, unauthorized feature changes, privacy concerns or possible charges.
Preserve immutable artifacts and the safe publisher. After publication, deploy
the exact published package to both owner installations, preserve each one's
independent personal state and verify executable/runtime identities. Clear only
pending entries actually published, after successful publication, in a normal
release bookkeeping commit; never change historical published notes.

### Hosted CI and cost

Keep lightweight standards, storage and repository checks automatic. Full Windows
compilation is workflow_dispatch only: use windows-candidate.yml as the canonical
normal official Release validation workflow, or run full CI on explicit request.
The all-engine Debug and specialized layout workflows are for relevant
investigations/explicit requests; a normal release does not require all three.
Pin candidate checkout to the intended immutable source and bind runtime evidence
to the exact executable/package tested. Hosted compilation of the same source
never establishes runtime validation of a different local executable.
Hosted CI is not a prerequisite for test-build refresh or an authorized local
commit. Use free GitHub infrastructure only; never enable paid runners, storage,
spending or account changes. Verify public visibility, standard runner labels,
short artifact retention, bounded useful caches and applicable billing controls
before release dispatch. If free execution cannot be established, report the
specific limitation rather than enabling expenditure. See PUBLICATION.md.

## Building ScummVM

Use the canonical workspace `run-build-release-cleanenv.ps1` wrapper. The private
workspace AGENTS.md supplies its absolute path, toolchain, shared dependencies,
build log and output location. Do not rediscover build tools from ambient PATH.
The wrapper isolates the toolchain and compiles incrementally by default; `-Clean`
requests a complete rebuild for technical reasons or official release validation.
Keep machine-specific paths and deployment targets in private workspace settings.

## Nox Archaist production ownership

The consolidated CE repository owns all Nox production sources and changes.
Read [the Nox maintenance guide](doc/ce-nox/README.md) for architecture,
the standard native build, regression checks and the acceptance handoff.
The independent Nox project and linked M4.5 candidate preserve historical
research and private evidence. Make future fixes in this checkout.

## Native gameplay test CLI

Prefer the opt-in native test interface for supported gameplay regressions. Read doc/ce-test-cli/README.md and RESULTS.md for protocol, isolation, tested renderer/engine boundaries and current evidence. Use the workspace clean-environment wrapper. Preserve historical integration evidence and accepted release binaries; refresh the owner's fixed test installation after focused validation. Do not use desktop input automation for these tests.

## Permanent CE save-slot policy

Before adding an engine or changing saving, loading, autosave, save metadata or
either save chooser, read [the CE save-slot policy](doc/ce-test-cli/SAVE-SLOT-POLICY.md).
It is the required contract for future engine work, not just an audit report.
Use the shared manual-slot policy hook and chooser; enforce the same restrictions
in the backend before any file or index write. For autosave engines, slot 0 is
reserved, labeled Autosave and protected against manual saving. Loading an
autosave must never overwrite the file being loaded. Preserve documented engine
exceptions, legacy saves and session ownership. Do not invent another per-engine
reservation convention. Validate empty and occupied reserved slots, manual-write
rejection, automatic saving and non-destructive restores; record runtime gaps
explicitly. Update the policy's engine table when adding or changing a policy.

## Atari ST interpreter reconstruction

Before changing Atari ST AGI behavior, read the owner's execution requirements
in `doc/ce-test-cli/AGI-ATARIST-RECONSTRUCTION.md`, the November 27 fidelity audit,
and `AGI-ATARIST-QUALIFICATION.json` beside them. Original interpreter execution
is the specification. Distinguish original verification from actual compiled CE
equivalence; Python source models and mapped handlers do not establish it.
Keep parent issue #34 and WP1–WP9 issues #296–#304 synchronized with milestones,
read back updates, and preserve proprietary evidence locally. Keep detection
experimental pending final qualification and owner approval. Continue beyond
the initial eight defects; the ledger records remaining interpreter-wide work.

## Permanent CE storage policy

Strict portable storage was accepted as functionally complete on November 8,
2026. It is permanent CE architecture. The accepted implementation commit is
ea764d2d390; Gooka integration must retain its storage behavior. Development,
commits, pushes and official releases follow the authoritative workflow above.

ScummVM Comfort Edition is portable by default. Application-owned persistent
state belongs beneath the executable directory permanently. External managed
storage overrides are rejected on the CLI and normalized to local defaults in
legacy INIs; game-data asset paths remain independent. Normal testing must not use the Windows user
profile as a storage destination. Use disposable portable installation copies
or the native CLI's existing owned isolated roots. Preserve accepted binaries,
legacy profiles and saves. Never add a silent AppData/Documents fallback.
Read doc/ce-portable-storage/README.md before changing storage policy.
Run devtools/ce/test_strict_storage.py after storage or upstream changes. Review
every raw-write inventory change; never refresh it merely to silence a failure.

## Consolidated development baseline

For official release mechanics use doc/ce-release/PUBLICATION.md and the existing
`devtools/ce/publish-approved-release.ps1`. Verify legacy workflow ID 374228258
is disabled_manually before every release-tag push. Never re-enable it, rebuild
within publication or replace sealed artifacts. An official-release request
provides the publication authority described above.

Use this consolidated checkout for CE development and builds; do not require a
historical branch name. The owner authorized workspace cleanup on November 12,
2026. It contains
upstream v2026.4.0, the Native Test CLI and always-on portable storage through normal
ancestry. Obsolete checkouts were audited and their unique files preserved in the
workspace's `cleanup-20261112` recovery archives. Preserve historical Git refs,
recovery archives and all accepted installations. The shared Git repository lives
at the workspace's `.scummvm-history.git`; do not recreate obsolete source trees.
Use the native `--test-cli` for gameplay tests whenever suitable engine
capabilities exist; keep its owned-root restrictions and hidden rendering intact.
Historical consolidation readiness and human-acceptance documents retain their
original candidate identities and coverage limits; they are not current approval
gates. Never represent old receipts as fresh tests of another executable.

## Local environment and deployment

The workspace AGENTS.md records the two fixed owner installation paths, shared
dependencies and build log. Do not create additional owner-facing installations,
shortcuts or pins per change. Follow [DEPLOYMENT.md](doc/ce-development/DEPLOYMENT.md)
for test-only development updates and dual official-release synchronization.
Preserve historical evidence and every installation's configuration, saves,
achievements, sessions and other personal state.
