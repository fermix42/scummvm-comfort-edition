# Standing GitHub Publication and Private Research Policy

Owner instruction, November 29, 2026. Applies throughout ScummVM Comfort
Edition, including Macintosh SCI0 and Atari ST SCI implementation projects.
Sections 1 and 5 were clarified by the owner on December 1, 2026 as permanent
policy for all current and future ScummVM CE development projects.

## Purpose

GitHub is the public development and project management record for ScummVM CE.
Keep that record complete and useful while protecting private research materials
and substantive private reference findings.
The private research workspace contains detailed reference evidence that is not
intended for public distribution. Maintain a strict separation between these two
environments.

## 1. Information appropriate for public GitHub updates

Public GitHub updates should focus on:

- Project objectives and scope.
- Implementation progress.
- Work package status and dependencies.
- Defects identified in publicly available ScummVM and ScummVM CE source code.
- Public upstream documentation and development history.
- Technical descriptions of changes to CE source code.
- Build results.
- Sanitized native CE regression test results.
- Acceptance criteria.
- Remaining implementation work.
- Known compatibility limitations.
- Conclusions from private reference testing only when their public disclosure has been authorized.

Use concise, independently written development summaries rather than reproducing
private research reports.

Administrative reporting that a private research work package or handoff has been
completed is permitted without publishing its contents or substantive reference
findings. Independently authored descriptions of CE source-code changes, build
results, and sanitized observations from executing CE or its automated tests are
permitted even when private research informed development, test design, input
selection, or test execution, or private game data was used as test input. Such
reporting must identify its evidence class and material limits. Use of private
inputs does not by itself make a CE execution result a private
reference-comparison finding. Raw
research materials, assets, extracted data, private fixtures/receipts, and
substantive original-interpreter findings and original-versus-CE comparison
conclusions remain restricted. Do not represent CE-only tests, source/function
probes, partial coverage, or work-package delivery as original-interpreter
equivalence or full qualification.

## 2. Information that must remain private

Do not publish the following without specific authorization:

- Original commercial game assets.
- Original interpreter executables or binary excerpts.
- Macintosh ROMs and operating system images.
- Original executable disassembly or decompiled source.
- Private reference media contents.
- Raw memory dumps.
- Original-game screenshots and recordings.
- Private emulator execution traces.
- Detailed proprietary binary layouts or extracted data.
- Private validation receipts and research fixtures.
- Local filesystem paths.
- Private repository contents or credentials.
- Detailed findings derived from private media that have not been approved for public disclosure.

Retain this material in the private research workspace.

## 3. Maintain two levels of documentation

### Private research documentation

Maintain comprehensive technical evidence, including original interpreter
analysis, emulator observations, screenshots, hashes, execution traces,
behavioral contracts and validation receipts.

This documentation exists to support implementation accuracy and reproducibility.

### Public development documentation

Maintain concise, independently authored summaries describing CE's implementation
status, publicly identifiable defects, corrective work, tests and remaining tasks.

Do not automatically copy private reports into public repositories.

## 4. GitHub progress reporting

When updating an issue, use the following structure where applicable:

- Current work package and status.
- Publicly supportable implementation findings.
- CE changes completed.
- Native CE verification completed.
- Remaining limitations.
- Next implementation work.

A GitHub progress update does not need to include every piece of research evidence
supporting the work. Detailed private evidence can remain in the private workspace
without being linked or disclosed publicly.

## 5. Publication approval

Routine publication of engineering progress that complies with this policy does
not require additional owner approval.

A publication objection should identify the exact proposed statement, the
applicable restriction, and the connection to the restricted material. Do not
withhold otherwise permitted administrative, source-code, build, native-test, or
limitation reporting solely because private research informed the work. Where
provenance is uncertain, identify the specific claim requiring clarification.
Existing requirements to respect automatic review, disclose provenance
truthfully, and avoid repeated blocked submissions remain in force.

Do not attempt to bypass automatic approval reviews, conceal the provenance of
information, or repeatedly submit substantially identical blocked content.

If a particular finding derived from private media requires specific disclosure
approval, retain that finding privately until approval is obtained.

Where possible, continue maintaining the public project record using independently
publishable source-code findings, implementation progress and project management
information.

If an update cannot be published without disclosing restricted information,
identify the specific material requiring approval and continue the remaining
development work.

Do not treat an individual publication restriction as a reason to halt unrelated
implementation, local testing or private documentation.

## Policy scope

Repository AGENTS.md governs workflow, approval and release initiation. This
policy governs information boundaries and does not add routine development
approvals. The one-time Macintosh reporting task is archived in
`doc/ce-development/HISTORICAL-MACINTOSH-REPORTING.md`;
it is not a recurring operational instruction.
