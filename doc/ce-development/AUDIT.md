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
| Snatcher | 245 | 198 | All 199 non-vendored files formatted; architecture exceptions below |
| Nox | 383 | 383 | All 383 files formatted; legacy interfaces retained |
| Common/backend/GUI infrastructure | 73 | 36 | 30 files cleaned in changed ranges, plus mouse bounds |
| SCI | 66 | 44 | 38 changed-range cleanups; generated data exceptions below |
| Remaining deltas | 338 | 252 | 93 changed-range cleanups; imports, vendor and concurrent work excluded |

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
- Snatcher uses extensive STL and fixed-width `_t` types in its standalone
  engine core. Replacing these across module boundaries requires dependency,
  serialization and focused-test review; it is not a mechanical formatting edit.
  Existing use is recorded technical debt, not permission for new parallel
  infrastructure. Audit ownership and Common integration before conversion.
- Nox already uses Common containers and streams; the scan found no
  `std::vector`, `std::string`, `std::map`, `std::unordered_map` or `std::deque`
  uses there. Audio buffers explicitly transfer malloc ownership to the mixer
  with DisposeAfterUse::YES. Legacy reference rendering still has three
  `uint32_t` locals and legacy field names; keep the historical interfaces stable
  until their reference-host boundary is reviewed.
- Shared mouse bounds: compact control flow obscures finite/range guards. Expand
  formatting while preserving float rounding and all comparisons.
- Macintosh SCI save policy uses ScummVM types and namespace conventions.
  Formatting covers CE changed ranges in 38 SCI files without changing code
  tokens. This does not requalify interpreter behavior or replace its own
  gameplay acceptance work packages.
- Review class-member names, ownership, error handling and comments manually in
  every remaining file. Automated formatting and portability patterns cannot
  certify architecture or detect all compatibility-sensitive names.
- Vendored libchdr, Nuked OPN2 and GENS code retain third-party conventions and
  licenses. Review integration boundaries; do not overwrite their attribution.
- No compilation database was available for a defensible clang-tidy run. Existing
  analyzer/portability configuration is retained. Real translation-unit static
  analysis and cross-platform qualification remain open.

## Cleanup verification and exceptions

Both engine sweeps preserve executable tokens, include order, identifiers and
payload constants (comments and macro continuation formatting may change).
Twelve CE-authored Snatcher files lacked license notices; they now have SPDX
GPL-3.0-or-later notices without fabricated authorship. The first small timing
header batch also sorted includes; the larger sweep retains existing order.
Automatic include sorting was disabled after a real build exposed dependency
and forbidden-symbol ordering requirements. Source include ordering still needs
review; do not suppress dependency failures by adding forbidden-symbol bypasses.

The expanded engine build passed with 65 warnings and no errors. The warnings
included a class/struct forward-declaration mismatch, shadowed archive parameters,
signedness, disabled STL exception support and vendor shifts. The declaration
and shadowing issues were corrected separately, along with explicit unsigned
comparisons that retain the existing integral-conversion behavior. Do not hide the remaining
warnings with global warning suppression or change serialized layouts to fix them.

The engine sweep passed 475 upstream unit tests, four CE contracts and all
62 Snatcher contracts. A fresh isolated native Nox smoke test passed title,
music initialization and menu input. Storage inventory changes were reviewed:
all 21 affected files retain identical API occurrence sequences and code tokens;
only their recorded formatting changed. All five storage contract checks passed.

Final confirmation: the exact final source built with three STL exception-support
warnings and no errors. The final Nox native smoke also entered new-game creation.
All five standards-checker tests passed. The post-cleanup inventory finds no
automated issues in the non-vendored Snatcher and Nox sources. Its remaining
file-level findings are four infrastructure files, two SCI files and 163 other
files, including preserved imports, vendor sources, concurrent work and review
boundaries below. Hosted CI has not been run.

Builds use the active authoritative working tree, which includes pre-existing
uncommitted Mohawk changes. Those changes were preserved and excluded from the
cleanup commits. These are working-tree verification results, not qualification
of an isolated release candidate; accepted installations were not refreshed.

Explicit remaining review boundaries:

- Gooka's 150 delta files are a synchronized import; preserve its source manifest
  and import verification rather than silently creating an untracked local fork.
- Preserve concurrent uncommitted Mohawk work. It was excluded from cleanup and
  must pass the standards checks when its owning task commits it.
- Preserve vendor Lua, Squirrel, TinyXML, ImGui, libchdr, GENS and Nuked OPN2
  licenses and conventions. Local adaptation boundaries require normal review.
- Seven formatting candidates were left untouched for license/provenance review:
  `devtools/cine_unpack_probe.cpp`, SCI `recorded_mouth_profiles.h` and
  `galaxy_data.h`, tests `audio/agi_atari_sound.h`, `audio/rate.h`,
  `common/macresman.h` and `system/null_osystem.cpp`. Do not assign a license to
  generated/reference material without establishing its provenance.
- The final scan also flags existing license-header gaps in
  `test/backends/platform/sdl/window-layout.h` and `test/system/null_osystem.h`.
  Its guard rule flags four AGI fixed-input program fragments and unguarded
  CxxTest suite headers. Review those against the test generator and inclusion
  context before adding guards; inherited test conventions are not proof that a
  new production header may omit its guard. The legacy null-system guard spelling
  remains unchanged.
- A naming/ownership/architecture audit is not proven by token-equivalent
  formatting. Snatcher's standalone-core migration, remaining warning analysis,
  generated-source provenance and real cross-platform static analysis stay open.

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
