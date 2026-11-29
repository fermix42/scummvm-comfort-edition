# Engineering audit status

Initial audit: November 29, 2026. This is an open cleanup ledger, not a claim
that the fork is fully compliant.

The reproducible source-delta inventory uses upstream v2026.4.0 and committed
CE HEAD ae50611184b. It covers 1,105 changed C/C++ files. A delta from an
upstream tag can contain subsequent upstream imports; findings must be checked
against history before attributing them to CE. Local unfinished changes are
excluded. Run `devtools/ce/audit_standards.py --help` to reproduce the inventory.

| Area | Files scanned | Files with automated findings | Status |
| --- | ---: | ---: | --- |
| Snatcher | 245 | 198 | Timing codec formatting corrected; broader review open |
| Nox | 383 | 383 | Save policy formatting corrected; broader review open |
| Common/backend/GUI infrastructure | 73 | 36 | Mouse bounds formatting corrected; broader review open |
| SCI | 66 | 44 | Macintosh and Atari ST manual review open |
| Remaining deltas | 338 | 252 | Manual attribution and cleanup open |

Counts precede cleanup. Formatter differences are candidates for review, not
proof of functional defects. Whole upstream AGI, SCI and AGOS sample headers
also produce replacements (363, 147 and 310 unified-diff lines respectively),
so only changed ranges are gated. No inherited source was globally reformatted.

## Confirmed findings and required follow-up

- Snatcher timing codec and Nox save policy: compressed declarations/control
  flow, left-bound references and mixed indentation. First batch applies the
  repository formatter without changing executable tokens, except include order
  and namespace comments. Save identifiers, payload layout and slot values stay
  unchanged.
- Snatcher and Nox use extensive STL and fixed-width `_t` types in standalone
  engine cores. Replacing these across module boundaries requires dependency,
  serialization and focused-test review; it is not a mechanical formatting edit.
  Existing use is recorded technical debt, not permission for new parallel
  infrastructure. Audit ownership and Common integration before conversion.
- Shared mouse bounds: compact control flow obscures finite/range guards. Expand
  formatting while preserving float rounding and all comparisons.
- Macintosh SCI save policy sample already uses ScummVM types and namespace
  conventions. Other SCI findings need changed-line/manual examination; a single
  compliant header does not qualify the SCI work packages.
- Review class-member names, ownership, error handling and comments manually in
  every remaining file. Automated formatting and portability patterns cannot
  certify architecture or detect all compatibility-sensitive names.
- Vendored libchdr, Nuked OPN2 and GENS code retain third-party conventions and
  licenses. Review integration boundaries; do not overwrite their attribution.
- No compilation database was available for a defensible clang-tidy run. Existing
  analyzer/portability configuration is retained. Real translation-unit static
  analysis and cross-platform qualification remain open.

## Tracking and completion

Permanent instructions, CE contribution policy and a changed-code CI workflow
are implemented locally. The inherited AI-based PR closer was removed from
CE's workflow files; upstream policy documents remain unchanged.

GitHub issue creation was rejected by automatic approval review. The requested
tracking checklist remains here pending publication approval:

- [x] Permanent instructions and standards
- [x] CE contributor documentation and PR template
- [x] Local automated checks and CI workflow implementation
- [ ] Hosted CI execution after an authorized push
- [ ] Full Snatcher compliance
- [ ] Full Nox compliance
- [ ] Full CE infrastructure compliance
- [ ] Full Macintosh and Atari ST SCI compliance
- [ ] Remaining CE enhancements
- [ ] Full manual audit, cleanup regressions and final qualification

Do not close the engineering assignment until the remaining work is completed.
