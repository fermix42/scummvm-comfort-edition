# Local CE program deployment

Repository AGENTS.md governs authorization. Requested development refreshes only
the existing test installation; an explicit official-release request authorizes
synchronizing both existing installations after publication. Never create a new
owner-facing installation, shortcut or pin per change. Exact paths are recorded
in private workspace AGENTS.md and a private deployment JSON file, outside the
tracked checkout. The tool has no personal installation or workspace defaults.

## Prepare and verify the program package

Use the canonical workspace clean-environment wrapper. CE_WORKSPACE is the
private workspace directory recorded by the local instructions:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$env:CE_WORKSPACE\run-build-release-cleanenv.ps1"
```

This isolates the toolchain and compiles incrementally by default. `-Clean` is a
complete rebuild for technical reasons or release validation. Do not compile
ScummVM solely to check policy documentation.

After the focused validation appropriate to a requested feature/fix, prepare a
fresh disposable program package with the existing base packager. It accepts a
working tree for development; its source SHA identifies HEAD and does not assert
that uncommitted edits were committed. Record changed-file status and the exact
executable hash with focused validation. Use the actual build/dependency/Visual
Studio paths already selected by the workspace wrapper; do not rediscover a new
toolchain. The existing dependency path is the workspace vcpkg_installed/x64-windows.

```text
python -B devtools/create_project/scripts/package-window-layout.py --root CHECKOUT --build CHECKOUT/build-scummvm/Releasex64 --vcpkg WORKSPACE/vcpkg_installed/x64-windows --vs EXISTING_VS_BUILDTOOLS_ROOT --sha HEAD_COMMIT --output EXISTING_VALIDATION_ROOT/NEW_CANDIDATE
```

The base packager copies executable, Release dependencies, CRT, bundled engine
resources/themes/translations and notices, checks AMD64 PE/import closure and
runs version/engine-registration smoke. It writes BUILD-MANIFEST.json with every
program file hash. Its layout preset is a disposable development file and must
not replace the owner's configuration. For official releases, use the sealed,
validated published candidate from PUBLICATION.md, not a new local build.

## In-place deployment

Close the intended CE processes normally before updating program files; never
force-kill the owner's session. Preserve the existing full installation backup
and historical evidence. Keep each installation's INI, saves, achievements,
sessions, downloaded/user data and other personal state independent. Never copy
one installation's personal state to the other. Do not delete stale files as a
side effect of refresh.

Plan a development test-only refresh, then apply it as part of the authorized
feature/fix iteration (the plan is a technical preflight, not a new owner gate):

```text
python -B devtools/ce/deploy_ce.py --config PRIVATE_DEPLOYMENT_CONFIG --package CLEAN_PROGRAM_PACKAGE
python -B devtools/ce/deploy_ce.py --config PRIVATE_DEPLOYMENT_CONFIG --package CLEAN_PROGRAM_PACKAGE --apply
```

The helper verifies original manifest hashes and rejects unsafe paths, links,
case collisions and non-program root files. It maps scummvm.exe to the existing
test executable filename selected by private configuration. It updates manifest-listed program files,
DLLs, resources and notices, preserves configuration/preset files and does not
traverse or delete personal data directories. Original overwritten program files
and a deployment receipt remain under the existing workspace validation storage,
the `backup_root` selected in the private configuration. A mismatch or locked file is a technical
failure: diagnose and retry the same validated program package, never discard
personal state. Partial writes are not reported as success; retained program
backups support recovery. No automatic rollback or process termination occurs.

## Synchronize an official release

Only after successful publication, download the public ZIP and checksum from
that official release. Verify them against the sealed release-artifacts.json,
extract to a disposable directory and verify source/version/executable identity.
Do not run CE in that extracted program directory before deployment, because
runtime-generated personal files would change its official file set.

```text
python -B devtools/ce/deploy_ce.py --config PRIVATE_DEPLOYMENT_CONFIG --mode official --package EXTRACTED_OFFICIAL_PACKAGE --published-zip DOWNLOADED_PUBLIC_ZIP --published-sha256 VERIFIED_OFFICIAL_ZIP_SHA256
python -B devtools/ce/deploy_ce.py --config PRIVATE_DEPLOYMENT_CONFIG --mode official --package EXTRACTED_OFFICIAL_PACKAGE --published-zip DOWNLOADED_PUBLIC_ZIP --published-sha256 VERIFIED_OFFICIAL_ZIP_SHA256 --apply
```

Official mode requires the ZIP hash and compares every extracted package file
with its ZIP member before preflighting both fixed destinations. It then updates
and verifies both installations. The checksum argument is derived automatically
from the verified official release, not separately approved by the owner. The
helper verifies byte identities; it does not independently query GitHub to prove
that an arbitrary supplied ZIP has been published. The release operator supplies
the verified public download under PUBLICATION.md.

Retain both deployment receipts and verify that each fixed executable path has
the official executable hash. Check CE-RELEASE.json and SOURCE-COMMIT.txt against
the official manifest, and all required runtime/resource hashes in the receipt.
The test executable's filename and preserved personal files intentionally differ
from a fresh ZIP. BUILD-MANIFEST/SHA256SUMS describe the original package; use the
deployment receipt for the actual renamed executable and preserved-INI mapping.
Do not claim full directory equality or copy the fresh package scummvm.ini over
an existing profile. Report the published version and both verified launch paths.

## Private configuration

Supply `--config` with the private JSON path, or set `CE_DEPLOY_CONFIG`. Keep that
file outside the tracked repository. It contains `backup_root` (an absolute
validation backup directory) and `targets.test`/`targets.release`, each containing
an absolute `directory` and an `executable` basename. The two targets must be
independent; backups must be outside both installations. Preserve the owner's
existing two targets in this private file. A disposable validation configuration
may select isolated copies; it must never replace the normal owner configuration.
Do not publish deployment receipts with local paths.
