# CE engineering standards integration

Tracking: [engineering standards issue #306](https://github.com/fermix42/scummvm-comfort-edition/issues/306).

ScummVM engineering conventions are permanent CE development requirements.
CE remains independent and permits AI-assisted and autonomous development with
truthful provenance. The repository and workspace agent instructions require
future work to follow [STANDARDS.md](STANDARDS.md).

## Integration scope

- CE contributor guidance and pull request template.
- Changed-code whitespace, formatting, commit, guard and license checks.
- Reviewed engine and shared-infrastructure cleanup with identifiers, save
  layouts, original resources and user settings preserved.
- Snatcher resource ownership through Common arrays/scoped owners and
  initialization of inactive scene/encounter arrays.
- Source-local MSVC STL configuration matching production's exception policy;
  standalone test exceptions remain enabled. Generated projects are checked.
- Verified project notices for TTE-generated tables and regression headers.
- Supported analyzer and clean detached-worktree verification modes.

This branch integrates the applicable reviewed engineering changes onto the
published development baseline. Unpublished Macintosh SCI feature changes and
related context-dependent cleanup remain with their implementation work.
Concurrent uncommitted development is outside the integration.

## Reviewed boundaries

- The standalone Snatcher core retains its C++11 STL/explicit byte-codec
  interfaces. Host integration uses Common facilities. Shared/weak audio-feed
  ownership and synchronization require a concurrency design before replacement.
- Constant-time patch-cache publication preserves the allocation budget.
  Compatibility-sensitive names, wire identifiers and inherited overrides stay.
- Bounded transactional scene copies retain their desktop stack budget; ports
  with smaller stacks need explicit qualification. Analyzer suggestions were
  investigated rather than globally suppressed.
- Vendor licenses/conventions and the synchronized Gooka manifest are preserved.
  Historical Nox reference-host interfaces remain outside native production.
- CxxTest suite inputs and the exact inherited upstream notice exceptions follow
  existing test-generation conventions. New production headers require guards.

Detailed research, reference material and private receipts are not published in
this ledger. Public verification reports describe native CE behavior and source
changes without claiming exhaustive gameplay or interpreter qualification.

## Verification and transition

Local implementation checks, clean builds, analyzer review and focused contracts
passed during engineering development. The publication branch is checked again
against its actual public baseline. Its hosted results will be recorded here
before this dedicated cleanup task is closed.

- [x] Permanent development instructions and contributor policy
- [x] Reviewed local changes and justified architectural exceptions
- [x] Publication-sensitive material and unrelated work excluded
- [ ] Hosted standards, storage and build verification
- [ ] Final integration and transition to routine maintenance

After integration, the standards are routine requirements for every change.
New defects and justified exception changes belong in normal focused development
issues; this assignment does not authorize further broad cleanup campaigns.
