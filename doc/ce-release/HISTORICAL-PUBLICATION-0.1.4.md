# Historical v0.1.4 publication record

Not current operational instructions; repository AGENTS.md and PUBLICATION.md
govern current releases. Original candidate identities/evidence follow.

## Historical v0.1.4 identity

- ZIP `scummvm-comfort-edition-0.1.4-windows-x64.zip`:
  `9993dcc02e43dd9c4bb4231c933d4d0c4d9a574a6340704ccaf5649525af494d`.
- Archived executable:
  `9600932ff4da2e490b3ae62e904909da9075f45405bb26b73315c88dfa159850`.
- Accepted source `3a6a4412ed2d728b4e4f88b52f2a97d0b259ba1f`;
  readiness documentation `a935413668fd07b00885745e5e6b6430ce8c773c`.

Acceptance remains final. Gooka is experimental; full completion, intro/audio
and save-dialog navigation remain incompletely verified. Preserve the complete
writable installation directory when upgrading. Independent bit-identical
executable rebuilding remains unverified. Infrastructure corrections do not
change any of these acceptance boundaries or the approved artifact.

## Local infrastructure verification (November 8, 2026)

PowerShell parsing and the check-only publisher passed against the approved
candidate, including hashing its archived executable. An incorrect approved hash
was rejected before network use. Four release-mechanics tests passed, covering
fixture archive determinism/non-overwrite, CE version identity and static
publication/workflow guards. The first sandboxed run could not access its
temporary fixture directories; the same four tests passed with normal temporary
directory access. No compilation, gameplay/storage acceptance, candidate rebuild,
network publication or workflow-configuration mutation occurred. Draft resumption
and remote upload verification are implemented and inspected; live publication
remains for the separately authorized operation.

At the November 8 checkpoint, v0.1.4 was prepared locally but **not safe to tag
yet**: permanent remote retirement of workflow 374228258 remains an explicit prerequisite. This task did
not change GitHub configuration or push the local corrections.
