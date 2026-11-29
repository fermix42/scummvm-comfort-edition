# Official CE release mechanics

Repository AGENTS.md governs authorization and release initiation. An explicit
owner official-release request authorizes the normal metadata commits,
release-related pushes, tagging, validation, publication and both local updates
for approved accumulated changes. Do not request separate source/ZIP/executable
hash approval. Compute, record and verify these automatically. Stop for genuine
material discrepancies, failed required validation, conflicting identities,
unauthorized scope, privacy concerns or potential charges. Ordinary development
and authorized local commits do not require hosted CI or these release steps.

## Source, notes and validation

1. Read the actual latest non-draft official GitHub release and peel its annotated
   tag to the source commit. Reconcile approved accumulated commits with
   `PENDING.md`. Prepare the next numbered final notes and update CE-RELEASE.json
   and base/ce_version.h consistently. Do not alter published historical notes.
   Include necessary metadata commits within the explicit release request.
   Leave unrelated/unapproved work in its existing checkout; use a clean isolated
   release worktree under existing validation locations when needed.
2. Verify public repository visibility and free infrastructure as described below.
   Read the live legacy workflow state BEFORE pushing any release tag:

   ```powershell
   gh api repos/fermix42/scummvm-comfort-edition/actions/workflows/374228258 --jq '{id,path,state}'
   ```

   Require `.github/workflows/windows-release.yml` and `disabled_manually`.
   Never re-enable it. Old tags still contain its automatic publisher. If the
   state is unexpected, stop and resolve the material configuration discrepancy;
   do not use skip-CI tricks or token suppression. Historical retirement commands
   and evidence are not repeatable release tasks.
3. Run appropriate final local standards/storage/focused checks and release
   clean-build validation through the canonical workspace wrapper. Release builds
   use a complete rebuild (`-Clean`); ordinary iterations use incremental builds.
   Push the in-scope release source normally, without force. Dispatch ONLY
   `.github/workflows/windows-candidate.yml` with `source_commit` equal to that
   full immutable commit SHA. The workflow must be available on the dispatch ref;
   if not yet on the default branch, integrate the authorized release workflow
   configuration before dispatch. Never substitute a moving branch checkout.
4. This is the canonical normal Windows x64 Release workflow. It retains all
   default enabled engines/features and explicitly enables monkey4, nox, gooka,
   snatcher and GIF, matching the normal local distribution generation command.
   Check the generated engine/features and package engine-registration results;
   do not substitute a reduced investigation configuration. The all-engine Debug
   ci.yml and specialized windows-layout-test.yml are only for relevant
   investigations/explicit requests, not additional mandatory release builds.
5. Observe successful CI for the intended source. Download its candidate ZIP,
   checksum, release-artifacts.json, CI-VALIDATION.json and draft notes before the
   temporary artifacts expire. Verify ZIP/executable/source identities and
   packaged required data/runtime files. Keep private acceptance data outside
   the distribution. The workflow records packaged smoke/import/storage checks
   against its exact executable; it does not claim private gameplay qualification.
   Run any additional required focused/native/owner acceptance on an extracted
   disposable copy of THAT candidate executable. Record exact source, ZIP and
   executable hashes with the results. A local executable built from the same
   source is a different artifact unless its hash matches; its runtime results
   cannot qualify the hosted executable. Failed validation stops release. If a
   rebuild is needed, create a new candidate and validate that candidate.
6. Retain the sealed candidate, checksum, manifest, identity-bound validation and
   final notes in existing local validation storage. `prepare_ce_release.py`
   prepares/seals clean committed candidates and refuses changed source/data.
   Its optional --validation record must match the source/executable. Never
   rebuild or repackage the validated ZIP during publication. Additional test
   records can remain outside the immutable ZIP. Create an annotated version tag
   at exactly the candidate source and push normally after the retirement check.
   Verify an existing tag rather than replacing it.

## Publish and synchronize

Use `devtools/ce/publish-approved-release.ps1` with -Candidate, -SourceCommit,
-Tag, -ZipSha256, -ExeSha256 and -Notes populated from the verified candidate
metadata, not a redundant owner approval. -DescriptionNotes remains available
for a distinct public description. Without -Publish it checks local integrity;
with -Publish it verifies retirement and the annotated remote tag, creates/reuses
one draft, uploads only missing matching assets, compares downloaded assets,
publishes and verifies the public ZIP checksum. Preserve its no-overwrite,
no-clobber and no-conflicting-tag guarantees. The three assets are the sealed ZIP,
its original checksum and final identity-bearing notes; GitHub supplies source
archives. Never print credentials or publish private evidence/local paths.

After publication, download/verify the public ZIP and follow
[DEPLOYMENT.md](../ce-development/DEPLOYMENT.md) to synchronize both fixed owner
installations to that exact package. Preserve independent configuration, saves,
achievements, sessions and other personal state. Verify all deployed program
files and record both executable hashes/version metadata. Only AFTER successful
publication, clear the PENDING entries actually published, retaining any remaining
entries, in a normal release bookkeeping commit authorized by the release request.
Do not rewrite the release tag or source to include that post-publication commit.

## Free infrastructure and retention

Use only this public repository and standard ubuntu-24.04/ubuntu-latest/
windows-latest runners. Never enable larger runners, paid storage, custom runner
images, paid services, extra cache allowance or spending. Full jobs refuse private
repository execution. Temporary candidate/layout artifacts retain for 3 days;
save reviewed candidates locally. Cache keys depend on pinned vcpkg, manifest
and overlays, never run ID or mutable generated compiler/status files. Candidate
and layout jobs share compatible Release cache keys and save only on exact cache
misses. Existing obsolete caches need not be deleted for routine development;
review usage before release rather than creating a new cleanup campaign.

Before dispatch, inspect repository visibility, runner labels, Actions artifact/
cache usage and applicable billing controls. Standard runner compute in public
repositories is free; storage controls must also be checked. See
[GitHub Actions billing](https://docs.github.com/en/billing/concepts/product-billing/github-actions)
and [budgets](https://docs.github.com/en/billing/how-tos/set-up-budgets).
If account-level billing is inaccessible, state exactly what is unknown. The
owner should verify GitHub Settings > Billing and licensing > Budgets and alerts:
a zero paid-spend allowance for Actions with "Stop usage when budget limit is
reached" enabled (alerts alone are insufficient), and Usage for Actions/storage.
In repository Settings > Actions > General, verify artifact/log retention and
that cache storage allowance has not been raised beyond the included amount;
Settings > Actions > Runners must not select paid/larger runners. Do not change
account-level controls without authorization. If a run might incur charges,
stop that run; this does not block unrelated local development or test updates.

## Historical evidence

Older publication identity/acceptance records are retained in
HISTORICAL-PUBLICATION-0.1.4.md. They neither select the current release source nor
add approval gates. The disabled legacy publisher must still be checked live
before every future release-tag push.
