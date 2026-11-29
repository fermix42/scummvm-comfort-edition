# CE development standards

These requirements apply permanently to all CE contributors, Codex sessions,
agents and delegated tasks. CE is an independent fork permitting AI-assisted
and autonomous development. Disclose assistance accurately; never invent human
authorship. Upstream submission and AI policies remain upstream's own policies.

## Authority and evidence

Reviewed November 29, 2026:

- [Upstream contributing](https://github.com/scummvm/scummvm/blob/master/CONTRIBUTING.md)
- [Formatting](https://wiki.scummvm.org/index.php/Code_Formatting_Conventions)
- [Coding and portability](https://wiki.scummvm.org/index.php/Coding_Conventions)
- [Naming](https://wiki.scummvm.org/index.php/Code_Naming_Conventions)
- [Commits](https://wiki.scummvm.org/index.php/Commit_Guidelines)
- Upstream `.clang-format`, `.clang-tidy`, PR template, GPL COPYING and
  maintained AGOS headers; local v2026.4.0 SCI and AGI implementations.
- Upstream master at a3c204eb1333ebfe9ae378db4257dbf62620b0ae: recent
  SNATCHER, TEENAGENT, TINSEL and HYPNO subjects confirm uppercase prefixes,
  present-tense descriptions and optional nested subsystem prefixes.

The four wiki pages were inaccessible (access protection or fetch failure).
Repository configuration and maintained code support the rules below; details
not directly verified in the wiki are CE's explicit requirements. Revisit the
wiki when available. The upstream PR template specifies a summary of 50
characters or fewer and body wrapping near 72 characters. Upstream history
also contains longer subjects; CE adopts the documented 50-character target.

## Code and review

The naming and formatting rules below target C/C++. Scripts follow their
language's maintained repository conventions (including Python snake_case and
four-space indentation); licensing, review and commit requirements still apply.

- Use tabs with width four; attached braces, unindented namespace contents and
  case labels, spaces around operators and after commas. Write `if (condition)`
  and `Type *pointer`, `Type &reference`. Expand compressed control flow and
  unrelated declarations. Use the checked-in `.clang-format`; no global reformat.
- Use `UpperCamelCase` types, `lowerCamelCase` functions, methods, parameters and
  locals, `_lowerCamelCase` class members and `kUpperCamelCase` enum constants.
  Simple public data structs may have unprefixed fields. Preserve established
  engine namespaces, inherited API spelling and externally defined identifiers.
- Use lowercase descriptive file/directory names consistent with the subsystem.
  Headers need unique uppercase subsystem/file guards. Keep implementation's own
  header first, then project infrastructure and engine headers in coherent groups;
  avoid incidental/transitive includes. Follow adjacent maintained code where
  upstream has multiple established orders. Do not mechanically reorder headers.
- Use ScummVM `byte`, `uint16`, `int32`, etc. for fixed-width runtime values;
  use endian helpers and streams, never native structure layouts for disk data.
  Check bounds, overflow, signedness and endian assumptions.
- Prefer Common containers, strings, streams, filesystem, config, events, timers,
  synchronization, logging and ownership utilities. Do not introduce alternative
  frameworks, duplicate utilities or unnecessary dependencies. Isolate necessary
  platform code in the existing backend and feature guards.
- Make ownership and disposal explicit; preserve RAII and error-path cleanup.
  Use Common::Error for engine-facing failures and the subsystem's established
  recoverable error conventions internally. Do not terminate on recoverable input.
- Document public contracts and nonobvious semantics, ownership and architecture.
  Remove repetitive narrative and comments that merely restate operations. Preserve
  useful interpreter rationale and legitimate attribution without exposing private
  research. Use Doxygen for public API documentation where appropriate.
- Preserve GPLv3+ compatibility and required existing copyright/license headers.
  Existing SPDX GPL-3.0-or-later headers remain valid. Third-party licenses and
  attribution must be reviewed before importing code; never replace them blindly.
- Review names, architecture, ownership, portability, error handling and comments
  manually. Regex checks cannot prove these properties. `.clang-tidy` already
  selects diagnostics, analyzer, performance, portability and bugprone checks;
  its naming options alone do not enable readability-identifier-naming. Run it
  with a real compilation database for affected translation units when available.

## Commits and verification

Use `SUBSYSTEM: Add concise present-tense description`, aiming for at most
50 characters in the entire subject; wrap prose near 72 characters after a
blank line. Valid examples include SNATCHER, NOX, SCI, AGI, AGS, COMMON, GUI,
BACKENDS, DEVTOOLS and DOC. Verify engine prefixes against configure.engine
and upstream history. New subsystem prefixes require review. Use one coherent
change per commit, separate formatting from behavior, and prefer linear history
within CE's integration workflow. Never rewrite published history or attribution
to satisfy these rules. Preserve truthful assistance trailers.

Before committing, stage only the intended files and run:

```
python -B devtools/ce/check_standards.py --staged --clang-format PATH_TO_CLANG_FORMAT
python -B devtools/ce/check_standards.py --message-file COMMIT_MESSAGE_FILE
```

Use clang-format 18.1.8 (CI uses clang-format-18). The checker formats changed
line ranges with `--sort-includes=false`, compares proposed replacements, checks whitespace and license headers
and flags selected portability hazards on added C++ lines. It never edits files.
Include order remains a review requirement: automatic sorting can violate existing
header dependencies and forbidden-symbol boundaries. Naming and semantic portability
remain mandatory review checks. Full-tree audit
is separate from the new-change gate; inherited debt is not silently waived for
new additions. Generated/vendor files need explicit review rather than mass edits.

Review the actual diff after every cleanup batch, run focused regressions and
the mandatory clean-environment build for source changes. Keep serialization,
configuration keys, resource identifiers, saves and settings compatible. Existing
storage, research, publication and installation instructions continue to apply.
