> CURRENT SCOPE — technical fidelity and outstanding compatibility criteria
> remain required. Earlier task sequencing, milestone authorizations and
> incremental/autonomous commit language below are historical; they do not
> authorize commits, pushes, releases or block normal test-build refreshes.
> Repository AGENTS.md controls the current workflow.

# Atari ST AGI Interpreter — Evidence-Driven Reconstruction and Fidelity Qualification

## Objective

Continue development of the Atari ST AGI interpreter in ScummVM Comfort Edition using the completed November 27, 2026 Atari ST KQ2 interpreter fidelity audit as the authoritative starting point.

Parent GitHub issue:

https://github.com/fermix42/scummvm-comfort-edition/issues/34

This is an **execution task**, not a request for another proposed plan or preliminary assessment. Update GitHub, establish the work packages, and immediately begin executing them.

The objective is a functionally faithful, native ScummVM CE implementation of the original Atari ST interpreter, using the original game resources.

I am not seeking cycle-accurate Atari ST emulation or a literal instruction-by-instruction translation of the Motorola 68000 executable. I am seeking equivalent interpreter behavior and a faithful gameplay experience within ScummVM CE.

## 1. Correct the development methodology

The completed audit demonstrates that the current CE implementation contains incorrect assumptions, incompatible inherited behavior, missing original functionality, and substantial unqualified subsystem behavior.

This methodology must change.

**The original interpreter is the behavioral specification. ScummVM is the implementation framework.**

Existing ScummVM AGI code, later AGI specifications, documentation, opcode annotations, and analogous implementations must not be treated as authoritative evidence of this Atari ST interpreter's behavior.

Reuse existing ScummVM code wherever its behavior is demonstrated to be equivalent. Implement edition-specific behavior wherever it is not.

The absence of evidence must never be resolved by inventing plausible behavior.

The objective is not merely to make King's Quest II playable. It is to establish that the interpreter itself is functionally correct.

## 2. Establish authoritative scope and baseline

Before modifying production code:

- Locate and review the complete Atari ST KQ2 interpreter fidelity audit dated November 27, 2026.
- Review its original CPU execution results, parser corpus, picture evidence, dispatch ledger, native CE pilot results and historical validation receipts.
- Inspect the current authoritative CE checkout, repository instructions, branch, working tree and existing implementation.
- Reconcile any development completed since the audit.
- Identify the current original interpreter, game images, emulator configuration and CE executable by their hashes.
- Preserve the audit and its historical evidence.

The audited original is King's Quest II VERSION 1.0 `KQ.PRG`, SHA-256:

`7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e`

Use the existing research infrastructure, including:

- `devtools/ce/audit_agi_atarist.py`
- `devtools/ce/compare_agi_atarist_beach.py`
- `validation/atarist-fidelity-audit-20261127`
- Unicorn M68000
- Capstone
- The installed custom Hatari CLI emulator
- The original unmodified game disks and interpreter

Do not generalize findings from this interpreter revision to later Atari ST AGI interpreters without independent evidence.

## 3. Restructure GitHub tracking

Use issue #34 as the permanent parent tracking issue for this interpreter reconstruction and qualification effort.

Read its existing body, comments and metadata before updating it.

Preserve the imported eXoScummVM report, original discussion, provenance marker, source references and historical information. Do not erase or misrepresent the original report.

Add a clearly identified current CE development section containing:

- The current implementation status.
- The audit conclusions.
- Confirmed findings F01–F08.
- The evidence-driven development methodology.
- The child issue checklist.
- Current progress and outstanding qualification gaps.
- Final acceptance criteria.
- Experimental detection status.

Search existing repository issues before creating new ones to avoid duplicates.

Create or reuse the following linked child issues. Each must reference parent issue #34 and contain its own scope, dependencies, deliverables, verification requirements and completion checklist.

### Work package 1 — Original-versus-CE differential testing infrastructure

Establish reusable testing infrastructure that compares actual original interpreter execution with actual compiled CE execution.

Support, as appropriate:

- Original machine-code routine execution using Unicorn M68000.
- Static analysis using Capstone.
- Full-system execution using the custom Hatari CLI.
- Native compiled CE handler execution.
- Native CE integration tests.
- Controlled initial state and equivalent input.
- State and output normalization where host representations differ.
- Reproducible test fixtures and machine-readable results.
- Executable hashes and evidence provenance.
- First-divergence reporting and useful diagnostics.

Existing Python source-contract models may remain useful research aids, but they are not substitutes for executing compiled CE code.

Where original routines require stubbed dependencies, explicitly document those dependencies and the resulting limitations of the test.

Build the infrastructure incrementally. Do not spend the entire development effort designing an elaborate harness before correcting known defects.

### Work package 2 — Movement, collision and room transitions

Resolve confirmed findings:

- F01: Immediate versus variable movement-step operand.
- F03: Original distance calculation, undrawn-object behavior and byte overflow.
- F05: Original left-edge room entry positioning.

Reverse-engineer and qualify the entire relevant motion subsystem:

- Movement commands and step handling.
- Direction changes.
- Follow and wander behavior.
- Positioning and repositioning.
- Object collision.
- Blocking rectangles.
- Water and land restrictions.
- Priority and horizon restrictions.
- Room boundary handling.
- Motion completion notifications.
- Interactions between movement and animation state.

Do not assume that inherited motion logic is correct merely because the game appears playable.

### Work package 3 — Command parser and dictionary semantics

Resolve F02.

Establish and implement the original behavior for:

- Input normalization.
- Case conversion.
- Whitespace.
- Punctuation and apostrophes.
- Dictionary lookup.
- Significant-word limits.
- Ignored words.
- Unknown-word rejection.
- Command acceptance and associated state changes.
- `said` conditions and their interaction with the parser.
- Empty, malformed and overlong input.

Reuse and extend the existing 987-input original parser corpus.

Execute the equivalent corpus against the actual compiled CE parser.

Retain native integration regressions for the demonstrated `look tree`, `look tree xyzzy` and `look tree!` discrepancies.

Verify that fixing the parser does not introduce regressions in other AGI interpreter versions.

### Work package 4 — Interpreter VM, opcode semantics and script scheduling

Resolve F04, including original hexadecimal opcodes `44`, `45`, `46` and `47`.

Implement the original no-op behavior of opcode `52` where applicable.

Qualify the entire original dispatch inventory:

- All 87 command entries.
- All 15 condition entries.
- Return and control-flow handling.
- Operand types and widths.
- Variable indirection.
- Arithmetic and overflow.
- Flag and variable state.
- Inventory state.
- Conditional evaluation.
- IF, OR, NOT and branching semantics.
- Script calls and returns.
- Global, persistent and exclusive logic execution.
- Resource loading and unloading interactions.
- Scheduler transitions and debug command paths.

Maintain a complete opcode qualification ledger.

A mapped CE handler is not proof of behavioral equivalence.

Distinguish static script presence, demonstrated runtime reachability and isolated command verification. Do not disregard an original command solely because ordinary gameplay has not yet reached it.

### Work package 5 — Graphics, pictures, priority planes and sprite composition

Resolve F06 using the palette extracted from the original interpreter.

Scope palette corrections to the verified interpreter edition.

Qualify:

- All 101 original picture resources.
- Visual and priority planes.
- Drawing primitives, lines and fills.
- All 186 original views and their 946 cels.
- Sprite decoding and mirroring.
- Clipping and transparency.
- Sprite sorting and priority.
- Background restoration.
- Picture overlays.
- Permanent objects added to pictures.
- Animation and cel transitions.
- Room redraw and scene composition.

Use direct plane and pixel comparisons where possible rather than relying exclusively on visually similar screenshots.

Distinguish palette-index correctness from intentional host display scaling, aspect correction and color intensity mapping.

### Work package 6 — Input, controllers, text and user interface

Reverse-engineer and qualify:

- Original keyboard and controller behavior.
- Keyboard repeat and event ordering.
- Diagonal movement and joystick behavior.
- Alternate keyboard modes.
- Original text font and rendering.
- Text attributes, wrapping and paging.
- Command-line input and editing.
- Status display.
- Inventory display.
- Show-object behavior.
- Numeric input and informational dialogs.

Preserve intentional CE interface improvements, including owner-requested keyboard shortcuts.

Do not mistake those deliberate interface differences for original interpreter behavior.

Document intentional differences separately from defects.

### Work package 7 — Timing, sound and random-number behavior

Resolve F07 and F08.

Qualify:

- Original speed-variable storage and effective execution cadence.
- Original timer and scheduler relationships.
- The established 60 ms timing behavior and applicable platform variations.
- The original random-number recurrence and rejection behavior.
- Initial seed determination.
- Random-number consumer order.
- Random state across save, restore and restart.
- Sound-resource interpretation.
- YM2149 register programming.
- Sound sequencing, duration and completion notifications.
- Sound interruption and replacement.
- Interactions between sound, script execution and timing.
- Pause, restore and restart behavior.

The existing Atari ST sound driver is an implementation to verify, not automatically a completed subsystem.

Compare register events, sequencing and gameplay-relevant timing against original execution. Use PCM evidence where useful without requiring identical analog hardware characteristics.

Do not assume matching random-number ranges establishes equivalent random behavior.

### Work package 8 — Disk resources, persistence and platform lifecycle

Qualify:

- Original disk and resource addressing.
- Resource boundaries and indexing.
- Disk changes and resource-loading transitions.
- Disk-error behavior relevant to gameplay.
- Initialization and restart.
- Portable CE save-state completeness.
- Restore behavior and state reconstruction.
- Interaction between persistence, timers, sound, RNG and script scheduling.
- Shutdown and relevant platform lifecycle behavior.

Preserve CE's portable storage, native save system, slot-0 reservation policy and modern save/load interface.

Original Atari ST save-file interoperability is not a requirement unless separately authorized. Investigate original save behavior to determine which interpreter state must be preserved.

Do not reproduce obsolete hardware limitations solely for historical fidelity where they have no relevant effect on gameplay.

### Work package 9 — Integrated interpreter qualification

Perform final integrated qualification after the preceding work packages satisfy their acceptance criteria.

Include:

- A complete review of the original interpreter's functional subsystems.
- Reconciliation of all original dispatch entries.
- Reconciliation of the subsystem and behavioral evidence ledgers.
- Representative original-game integration scenarios.
- Original-versus-CE differential execution across meaningful gameplay transitions.
- Automated gameplay progression where practical.
- Save, restore and restart integration scenarios.
- Regression coverage for other supported AGI versions.
- Clean builds and applicable repository test suites.
- Final documentation of intentional differences and remaining limitations.

A successful intro, a playable opening room or a small collection of passing gameplay scenarios is not sufficient to establish interpreter fidelity.

Keep experimental detection until the final qualification criteria are met and the owner approves promotion.

Do not publish a release solely because individual work packages have been completed.

## 4. Mandatory subsystem execution workflow

Apply the following process to each subsystem and behavioral contract:

1. **Investigate:** Analyze the original executable and relevant original resources.
2. **Establish:** Document original operands, state changes, output, side effects, boundary conditions and subsystem interactions.
3. **Compare:** Execute equivalent cases against the existing compiled CE implementation.
4. **Correct:** Modify only the behavior that is missing, incompatible or unsupported by evidence.
5. **Verify:** Execute independent differential tests and relevant native integration tests.
6. **Regress:** Confirm that changes do not break previously qualified behavior or unrelated interpreter versions.
7. **Document:** Update the technical evidence ledger and GitHub tracking.
8. **Continue:** Proceed to the next unresolved contract or work package.

Whenever practical, establish a failing regression against the pre-fix implementation before applying the correction.

Do not modify the original game resources or scripts to accommodate CE implementation defects.

Do not write tests whose expected behavior is derived solely from the CE implementation being tested.

Do not treat successful compilation, source inspection or internally consistent tests as sufficient evidence of original-interpreter fidelity.

## 5. Evidence classification

Maintain a durable, version-controlled qualification ledger covering the complete original interpreter.

Use the following classifications:

- **Verified — static:** Established through original executable analysis.
- **Verified — dynamic:** Established through original interpreter execution.
- **Verified — both:** Supported by both methods.
- **Verified equivalent:** Actual compiled CE behavior independently demonstrated to match the established original contract.
- **Inferred:** Plausible but not conclusively established.
- **Unsupported:** Implemented without sufficient original evidence.
- **Contradicted:** Demonstrably different from original behavior.
- **Intentional CE difference:** Explicitly authorized modernization or documented project policy.
- **Blocked:** Qualification cannot currently proceed for a documented reason.

Original-behavior verification and CE-equivalence verification are separate requirements. Record both.

For each relevant contract, record:

- Original routine address or other evidence reference.
- Interpreter identity.
- Behavioral contract.
- Current CE implementation.
- Verification method and coverage.
- Known limitations and discrepancies.
- Regression test references.
- Implementation commit references.
- Current qualification status.

Inventory completeness must not be misrepresented as semantic completeness.

## 6. GitHub progress reporting is mandatory

GitHub must remain synchronized with actual development progress throughout this effort.

Whenever a meaningful implementation or qualification milestone is reached:

- Update the relevant child issue checklist.
- Post a concise progress comment containing the established behavior, changes made, tests executed, results, commit references and remaining work.
- Update the parent issue's overall checklist and status.
- Record newly discovered defects and qualification gaps.
- Reopen previously completed work if later evidence invalidates its qualification.

Do not wait until the entire project is finished to update GitHub.

Do not close an issue merely because code was written or because the implementation compiles.

A child issue may be closed only when its acceptance criteria are satisfied by documented evidence. Link the corresponding commits, pull requests and test results.

Avoid accidentally closing parent issue #34 through automated commit or pull-request closing keywords.

Keep #34 open throughout implementation and final qualification.

Use meaningful updates rather than posting a comment for every individual test.

Verify that GitHub writes succeeded by reading back the updated issues. If GitHub access temporarily fails, maintain a durable pending-update ledger, continue unaffected local work and reconcile GitHub when access is restored. Do not claim that unpublished updates were successfully posted.

## 7. Research integrity and limitations

This project is legitimate vintage game software preservation, compatibility development and native interpreter reimplementation.

Research is limited to the supplied original game interpreter, locally available game resources, emulator execution and the authorized CE source repository.

Keep proprietary executables, game assets, raw memory dumps, original disk images and other private validation artifacts out of public commits and GitHub issues.

Publish reusable research tools, behavioral findings, appropriate test code and non-proprietary evidence summaries.

If tooling, environmental limitations or safety restrictions prevent a particular analysis:

- Document the actual blocker.
- Identify the exact behavior that remains unverified.
- Use other permitted, technically valid research methods where available.
- Continue independent work that is not blocked.

Do not silently substitute assumptions for unavailable evidence.

Do not attempt to circumvent safety restrictions.

## 8. Preserve intentional CE functionality

This is a fidelity reconstruction, not a removal of CE improvements.

Preserve the existing intentional enhancements, including:

- Native ScummVM integration.
- Portable storage and saves.
- Modern file choosers.
- Save-slot policy.
- Owner-requested F5 save, F7 restore, F9 restart and F2 recall.
- Other explicitly authorized comfort features.

Maintain a documented distinction between original interpreter behavior, host implementation details and intentional CE enhancements.

Avoid unrelated refactoring and prevent edition-specific corrections from changing other AGI interpreters unless separate evidence establishes that those changes are appropriate.

## 9. Execution priorities

Establish the GitHub tracking structure and the minimum viable compiled-CE differential testing infrastructure first.

Then prioritize the confirmed defects in the audit's recommended order:

1. F01 — Movement step.
2. F02 — Parser semantics.
3. F03 — Distance.
4. F05 — Room-edge positioning.
5. F06 — Edition-specific palette.
6. F04 — Missing commands.
7. F07 — Speed state.
8. F08 — Random-number behavior.

Follow these corrections with systematic qualification of every remaining subsystem and contract in the audit.

The work packages are organizational boundaries, not a requirement to finish every aspect of one subsystem before correcting a confirmed high-priority defect in another.

Do not return to a gameplay-driven development cycle where the owner must discover defects manually before investigation begins.

Manual owner playtesting is valuable for final experiential validation, but it is not a substitute for technical qualification.

## 10. Definition of completion

The project is not complete until:

- All confirmed audit findings are resolved and independently regression-tested.
- Every original command and condition has a documented behavioral contract and qualification disposition.
- Every functional subsystem has been systematically investigated and compared.
- Applicable compiled CE behavior has been demonstrated to match original behavior.
- No material undocumented assumptions remain.
- All intentional CE differences are documented and preserved.
- Remaining limitations are explicitly identified and submitted for owner acceptance.
- Applicable builds, regression tests and integration tests pass.
- GitHub child issues and parent issue #34 accurately reflect the evidence.
- A final qualification report identifies the exact supported interpreter revision, source commit, tested executable and established coverage.

Do not claim exhaustive fidelity where the evidence establishes only bounded coverage.

## Begin execution now

Update issue #34, create or reconcile its child issues, establish the qualification ledger, and begin implementation and verification.

Make incremental, reviewable commits and keep GitHub current as work progresses.

Do not stop after producing the plan, creating the issues, fixing the eight known findings or achieving another successful gameplay demonstration.

Continue through the complete interpreter qualification effort, checkpointing actual progress and unresolved work whenever necessary.

The original interpreter is the source of truth. Every implementation decision must ultimately be traceable to evidence or an explicitly authorized CE design choice.
## Tracking established

Parent #34 preserves the imported report. Read-back verified child issues:
WP1 #296, WP2 #297, WP3 #298, WP4 #299, WP5 #300, WP6 #301,
WP7 #302, WP8 #303 and WP9 #304. All remain open.
The machine-readable ledger is `AGI-ATARIST-QUALIFICATION.json`.
Audit preservation commit: `81f5037d2b6`. Experimental implementation checkpoint:
`92218586abb`. Historical baseline receipts and working-tree snapshot are private
under workspace `validation/atarist-reconstruction-20261127`.
