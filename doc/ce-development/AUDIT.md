# CE engineering compliance ledger

Updated November 29, 2026. Continuation baseline: f54d30daf91. The accepted
formatting, permanent instructions and contributor-policy foundation was reused;
no second formatting sweep or repository-wide preliminary audit was performed.
The initial upstream-release delta inventory remains the scope reference.

## Work package status

| Work package | Status | Disposition |
| --- | --- | --- |
| Permanent instructions and CE contribution policy | Complete | AGENTS.md and STANDARDS.md remain mandatory; CE permits AI assistance |
| Snatcher architecture and naming review | Complete with reviewed boundaries | All 199 non-vendored C/C++ files inventoried; standalone core retained, host ownership migrated |
| Nox review | Complete with legacy boundary | Native production uses Common; historical reference-host interfaces preserved |
| Common/backend/GUI review | Complete for this pass | Portable storage, shared save policy and existing Common interfaces retained |
| Macintosh SCI review | Complete with reviewed boundaries | Helper dependencies declared; generated-table provenance traced to the TTE project |
| Atari ST SCI and remaining CE integration review | Complete for this pass | Review shared SCI/platform paths; do not conflate AGI reconstruction or claim interpreter qualification |
| Gooka and vendor integration boundaries | Reviewed and preserved | Gooka manifest verified; no import or vendor source changed |
| Concurrent Mohawk development | Excluded from cleanup | Existing edits retained; owning task must run changed-code checks when committing |
| Automated enforcement | Operational locally | Six checker tests, generated Windows policy checks and source/commit gates pass |
| Translation-unit analysis | Completed | Full MSVC analyzer rebuild with actual Release settings; findings dispositioned |
| Generated SCI table provenance | Resolved | Headers match the GPL TTE release source, apart from indentation; project notices added |
| Hosted CI and public tracking issue | Authorization pending | No push, hosted run or issue-creation retry performed |

Completion here means a systematic engineering review with scoped, justified
exceptions. It is not a claim that formatting proves correctness, every port has
been executed, or every game/interpreter behavior has been requalified.

## Confirmed corrections

- Configure MSVC's STL no-exception implementation only for production Snatcher
  translation units in engine and detector projects. The prior C4530 warnings
  came from vector/ostream internal handlers with production unwinding disabled.
  No warning is suppressed; standalone assertions and allocation-failure tests
  retain exception support. Correct the meta-engine include dependency exposed
  by that configuration. CI verifies generated project scope.
- Use Common arrays, scoped candidate/CUE owners and a noncopyable stream owner
  in the filesystem adapter. Preserve core byte-buffer interfaces and source
  lifetime ordering. Failed candidates and duplicate sources dispose correctly.
- Initialize inactive environment/encounter fixed arrays before scene staging
  copies them. Keep readiness flags false and parsed data/layouts unchanged.
- Add direct Common type includes to Macintosh SCI helper headers.
- Restore the adapted Cine unpacker's collective GPL notice and mark three
  verified CE-authored regression headers without inventing author metadata.
- Add guards to four AGI fixed-input headers after checking their sole inclusion
  context. Recognize actual CxxTest suite inputs and three exact inherited
  upstream license-notice conventions in the checker.
- Add supported analyzer and detached-worktree verification modes to the existing
  clean-environment script; retain its default authoritative checkout/build.

## Reviewed exceptions

See [STANDARDS.md](STANDARDS.md) for the permanent dependency boundaries.

- The standalone Snatcher semantic core keeps STL containers, exact-width types,
  byte codecs, shared/weak feed ownership and synchronization. Core contracts
  remain independent of a ScummVM system instance. Common integration is used
  at the host boundary; this is not permission for new parallel frameworks.
- Common shared-pointer counts are non-atomic. Replacing cross-thread audio
  owners is not equivalent. The patch cache's constant-time map swap preserves
  transactional publication and allocation budget; copying replacement is not a
  cosmetic cleanup.
- Analyzer parser/output-record initialization suggestions, masked CRC indexing,
  exact command comparisons and bounded scene staging were investigated.
  Two inactive-record defects were fixed. Generic advice on inherited APIs and
  vendor internals is not treated as proof of an engine defect. Smaller-stack
  ports need an explicit budget for transactional scene copies.
- Vendor licenses/conventions and Gooka's synchronized source/manifest remain
  intact. Historical Nox reference-host names and types are retained outside its
  native production module rather than renamed without a compatibility design.
- Upstream rate/null-system tests inherit repository GPL without individual
  notices. Their exact-path exception cannot authorize removal of an explicit
  notice. CxxTest suite inputs follow established generator conventions.
- SCI `recorded_mouth_profiles.h` and `galaxy_data.h` entered in import 790655ad631.
  Further tracing confirms both match the SQ5 Trash Talkin Edition 0.2.12 GPL
  release source patch, apart from indentation. The project-generated Voice Studio
  data/settings provenance is resolved. Project SPDX notices were added without
  changing table contents or inventing individual authorship. The earlier open
  item resulted from stopping the trace at the CE import.

Detailed source inventories, diagnostic dispositions, provenance evidence and
validation receipts are retained privately. Public updates must be independent,
concise development summaries under the standing publication policy.

## Verification

- Working-tree Release build passed after the substantive Snatcher changes.
- 475 upstream unit tests, four CE contracts and all 62 Snatcher contracts passed.
- Five strict-storage tests, five Gooka importer tests, six standards-checker
  tests and real generated engine/detector policy checks passed.
- Complete MSVC analyzer rebuild: zero errors; initial 109 diagnostics reduced
  to 95 after correcting inactive arrays. Remaining categories were reviewed,
  not globally suppressed. The production C4530 mismatch is resolved.
- Clean detached code checkpoint 7a678b8af78 built Snatcher, Nox, SCI, AGI and
  shared infrastructure through the checked-in clean-environment script. The
  initial cold build had six vendor/compiler warnings and no errors; final
  rebuild passed with zero warnings and zero errors.
- Native isolated Snatcher startup/frame smoke and Nox title/music/menu/new-game
  creation smoke passed against that executable. This is engineering regression
  evidence, not full campaign or original-interpreter qualification.
- Isolated qualification contains committed source only, without the unrelated
  Mohawk edits. Existing acceptance installations were preserved.
- The subsequent generated-header changes add license comments only. Existing
  isolated build/runtime evidence remains applicable; no fresh gameplay pass is
  claimed for these comment-only changes.
- Hosted CI has not run. It needs an authorized push; the previous issue creation
  was rejected by automatic approval review and was not retried.

## Remaining blockers

1. Authorize a reviewed source push and observe hosted CI.
2. Approve the prepared concise GitHub project-management issue before publication.

All independent local implementation, source review and verification in this
engineering pass is complete. Keep these external requirements open until the
corresponding evidence or authorization is supplied.
