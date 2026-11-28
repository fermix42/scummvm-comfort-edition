# WP2 continuous execution checkpoint

Owner objective: complete all of issue297 movement/collision/room lifecycle,
including dependent WP4/5/7/8 work. Parent34 stays open. Do not stop at findings
or commits. The acceptance matrix is AGI-ATARIST-WP2-ACCEPTANCE.json. The full
owner assignment was read from the attached pasted-text-1.txt on November28.

## Current work

- HEAD fixture checkpoint ef465067f26 follows F28 commits540e2e35c71/6a585e87a87.
- Existing unrelated engine/release/Mohawk changes must be preserved.
- Complete original1516 execution (256 cases,2048 frames, no helper stubs) is
  captured privately in frames-original/original.json. It configures the actual
  original16-color graphics dispatch vectors and executes real sort, background,
  blit, collision, priority, animation and motion code.
- Compiled baseline frames-before.exe SHA256
  a4f25f0cbd6d840327b41326c2b63bf503c3fed1dec77e1da3eccd648ac0bfd1:
  all256 cases disagree;1816 object-state frames and896 RNG-state frames differ.
- Production corrections committed as ab94ce2c4e8: previous snapshots at movement attempt,
  rollback to previous coordinates, AI/cycle interleaving after scripts, internal
  loop/cel updates without script clipping, shared first motion/cycle byte,
  aligned original background backups and alias backup ownership.
- frames-correction.exe SHA256
  afc18f1252e11aabfce3c5f3a60299fa85352eefce2aef319948305c989fadcf:
  192/256 pass; remaining64 all show original reverse.loop at cel0 does not
  complete. This is now corrected in source. No whole-subsystem claim.
- build-frames-reverse-and-pixels.log completed successfully; candidate
  bc0f797f69f9aff960e8b52bf2f26c66431c93324b8418044e938469833b4949
  passes all256 cases/2048 frames and exact RLE planes. Intro/original beach/YM,
  bell/save-load2.94007s, CE keys/autosave/cold restores, DOS and475+4+62 pass.
- Fresh original direct-plane oracle completed: frames-original-pixels/original.json,
  trace_schema2. It retains all2048 full visual/priority planes as lossless RLE.
- The first intermediate correction build is excluded in
  frames-first-build-INCOMPLETE.txt because source writes finished after it began.

## Next execution

Continue expanded frame flags/dimensions/long runs and actual VM scheduling.
The current bounded full-frame matrix passes, but does not complete WP2.
Run native intro/bell/console/saves and DOS regressions after material changes.
Record new findings/commits/ledger and GitHub milestones, read back writes, then
continue expanded per-frame cases, actual VM scheduling and room lifecycle.

## Newly identified boundaries requiring work

- Original scheduler3834..3990 executes scripts before1516. Full production
  interpreter-cycle comparison with fixed synthetic programs remains to build.
- Original reverse.loop at already-zero cel stays active; finite normal/end/
  reverse transitions, direction tables and script changes need expanded cases.
- The loadGame pointer rebuild calls setView, which overwrites restored V1 step,
  cycle period and countdown with resource headers. Establish a compiled failure
  before fixing it, then verify movement history across warm/cold restores.
- relocation-long-original.json records10M-instruction original searches from0,37,
  width1: isolated target158,167, isolated target0,167, all-black each remain in
  search after273638 checks (208358 after byte-counter rollover). These are censored
  runs, not proof of eternal nontermination or CE equivalence. Preserve safe host
  boundaries; investigate long finite search ordering and safe impossible handling.
- F28 ignored horizon, automatic priority, all relevant cel dimensions and signed
  geometry remain. Original validity can permit partial sprites/unsafe downstream
  addresses; do not reproduce unsafe memory behavior.

## Reproduction paths

Authoritative checkout: D:/Codex Projects/scummvm-private/scummvm-ce-2026.4.0-consolidated.
Build only through workspace run-build-release-cleanenv.ps1. The sandbox cannot
establish S:; the same script has been run with reviewed escalation. A build/link
normally takes about3 minutes; keep only one release build live at a time.

Python314 needs PYTHONPATH set to workspace validation/cga-issue712/python for
Unicorn/Capstone. Original PRG is native-cli-validation-local/kq2-atarist/implementation/interpreter.prg.
Game is validation/atarist-reconstruction-20261127/font-game. Extrapath is checkout
dists/engine-data. Evidence/runtime are under validation/atarist-reconstruction-20261127.
No original game assets, dumps or proprietary artifacts may enter public commits.

GitHub34 and297 were updated/read back for the256-case baseline milestone.
Affected dependent issues299/300/302/303 need milestone updates as work qualifies.
All nine packages remain open; no owner installs, release, detection promotion,
remote push or desktop input is authorized by this assignment.

## Active extension

Extended fixture/read-only inspection is uncommitted. Release build
build-frames-extended.log and original64-frame oracle frames-long-original are
currently running. Inspect actual process handles, then compare --long-frames
against the completed schema2 oracle. --step-boundaries adds0/4/255 step sizes.
Do not treat an observation timeout as process failure. No owner installation
has been touched. Github full-frame body/comment readbacks are verified.
