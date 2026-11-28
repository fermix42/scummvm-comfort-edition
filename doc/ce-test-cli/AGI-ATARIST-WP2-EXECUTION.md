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
- Restore timing investigation resolved: actual original51d4..520a/6cb0 resets
  step/cycle/count from view headers too. Three compiled controlled cold restores
  match. No timing-preservation correction was made; full history replay remains.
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

## Extended frame results / next build

frames-long:256 cases/16384 frames,6 cases differ only in NPC border slots.
frames-step-before:384 cases/3072 frames (steps0/4/255),107 cases differ only in
those slots. Source global.cpp now maps exact ST BORDER_CODE to raw7 (objectID)
and BORDER_TOUCH_OBJECT to raw8 (edge), preserving other V1 mappings.
Build-frames-NPC-border.log is running (process handle54682 in this session).
After completion, copy candidate under private runtime, rerun both --long-frames
and --step-boundaries with their completed schema2 original oracles.
restore-motion-original.json and restore-motion-cold/summary.json record original
metadata stage and three successful compiled cold restores; this is a controlled
serializer fixture, not whole movement-history qualification.

## Actual scheduler checkpoint

New fixed-program movement_scheduler fixture executes original3834..3990 through
1516 and actual compiled interpretCycle(fixture=true). The bool only suppresses
recursive native CLI frame callbacks/counters; ordinary production calls default
false. All synthetic input programs are fixed in fidelity_movement_programs.h.
320 original cases/2560 frames captured in frames-scheduler-original/original.json;
baseline movement-scheduler-before.exe89126c9731645cb4a0f6c47cfb90ab129613de766428c41ba60dc933f7503539
has136 failing cases. Programs0/1 (notification reads/position/reposition) pass.
Program2 reveals shared byte lost across V1 end/reverse-loop and wander commands.
Program3 reveals original NPC move completion sets player control globally.
Program4 reveals original block command writes fourth operand overx2, retainsy2;
original target test differs from inherited boundary-crossing check.
Uncommitted corrections in op_cmd.cpp/motion.cpp plus fixture input echo/retained
y2 cases are building in build-movement-scheduler-correction.log, handle91570.
NOTE motion.cpp inactive-block flag clearing was written AFTER this build began
and its object had compiled; it requires a sequential rebuild after this build
completes. Use the intermediate candidate as pre-fix evidence for retained-block
y2=110 cases if applicable, then rebuild. No source edits during subsequent builds.
scheduler-retained-block-original/original.json has64 cases/512 frames, no stubs.
Next: finish these cases, then activate ego and test original v12 publishing vs
input-direction latch8581; motion helpers currently update v12 immediately and
interpretCycle copies it back to ego, unlike original3834..385a (investigate with
actual compiled ego scenarios before correction).
Persistence TODO: original save globals include block.active/rectangle and input
latch; CE current save omits block fields. Investigate/execute and preserve valid
legacy12/13 compatibility if a version14 extension becomes necessary. Original
restore timing reset is verified; do not undo it as a speculative bug.

## Direction-latch scheduler result / persistence gate

Candidate scheduler-direction-latch.exe6a87ff4491f12ebb09d10a27123f6ba4b1c93d9942c9985794a0795f3d13e732
passes all schema4 scheduler suites:320 base+64 retained-block+64 active-ego cases,
3584 frames, actual original3834..3990 vs compiled interpretCycle. Schema4 compares
active-motion count, shared first byte, step/cycle period, controller8581 latch,
rawv12, all other state and exact RLE planes. Prior32 inactive-field comparison
failures are retained with NORMALIZATION-GAP.txt, not treated as engine defects.
F37 active-ego baseline67d6085ce14018c9beff9ec6761c3c6522c442e3b5732e2ec49716127c67c62e
failed64/64 cases at rawv12 frame0/4. Controller latch is now _st10Direction,
published to rawv12 once before scripts, not republished by AI or post-VM copy.
Startup/restart clears it; old12/13 restores temporarily derive it from rawv12.
Real integration DOS passed; unskipped intro currently running handle13914.
Native saves test FAILED one-pixel cold-restore drift109->110, with pre-save
ego direction3 but controller latch0. This proves current13 format loses the
independent latch: deriving from v12 resumes movement. Must implement explicit
validated movement metadata (planned ST version14) for direction and block state,
keeping genuine12/13 compatibility, reserved-slot policy and DOS11 unchanged.
Do not call this candidate whole-lifecycle qualified or update owner installs.
Current release build is terminal; no release compiler is live.

Remaining production changes since300270008a9 are uncommitted, plus fixed VM
program header and schema4 oracles. All original captures live under existing
validation/atarist-reconstruction-20261127. Do not edit source during a live build.

## Save14 and relocation-shape checkpoint

Original save-movement-original.json executes54dc/4fb4, file I/O stubbed only,
and proves direction8581,block8583,rectangle870a..8710 survive payload restore.
Native movement-save14-atomic.exeb2fe6469f060465130c916586fac69dd8bef8199fb94d9ecf6ada1472a7226de
passes original-derived fixed movement globals cold restore,20 memory/10 disk
extension guards (atomic paused full object/vars/flags/list/block/latch snapshot),
genuine13 cold-load/upgrade14 with source unchanged, genuine12 cold-load/upgrade14/
restart plus271 registry memory/7 disk guards, three timing resets, modern chooser,
F2/F5/F7/F9/autosave/manual0/cold restores and DOS movement/save-load/version11.
320 actual scheduler cases/2560 frames freshly rechecked. Prior6a87 candidate has
all448 scheduler cases/3584 frames pass. Intro on6a87 completed PASS (handle13914).
Original relocation-shapes-original has28480 cases; relocation-shapes-compiled
passes all, all178 actual shapes, horizon ignored/enforced, automatic/fixed4,
selected x/y boundaries, ego/NPC and four scenes. Long/signed/impossible stillopen.
First movement-save14-persistence atomicity attempt compared separate CLIinspect
responses and saw only a normal animation cel advance; NORMALIZATION-GAP retained.
Production load now tested atomically through fixed movement_reject_load fixture.
No owner install/profile/save touched. Unrelated dirty engines preserved.

## Next direction-input investigation

Original25dc differentiates joystick3510 from keyboard3660 (old have-key tool
labels reversed; fix documentation only, established empty hardware stubs unchanged).
Keyboard repeat toggles against independent byte8708, not ego direction8581.
Original40e4/2f78 clear8708 with controller latch; original save globals includeit.
Current native keyboard handler uses ego.direction and sets normal motion under
playercontrol, while original enabled69de updates only8581. Need compiled baseline.
New direction_input fixed fixture added (production unchanged), build-direction-
input-baseline.log live session98239. Do not edit engine sources until terminal.
After success copy private candidate; run agi_atarist_direction_input_differential.py
with --exe/--game/--extra/--interpreter/--artifacts (new directory). It captures
576 original cases twice (base0 and relocated1b018), real3660/373c/25dc/69de,
only TOS BIOS3e96 fixed console records stubbed, then compares compiledhandler.
Original v2 report had648 cases including unmapped center scan; finaltool restricts
8 mapped directionkeys. Initial direction-input-original is INVALID: BIOS wrapper
stack guard expectedfunction6 beforetrap selector1; no production correctionused.
Previous-key parameter currently has no hoststate; baseline intentionally leaves
it unrepresented rather than substituting into ego. Compare3 observable fields;
original key_direction is recorded independently. Capture beforefix, then implement
separate key latch and qualify. Native14 extension is bounded/NOT final whole-input
persistence; add backward-compatible revision if independent8708 required.
Do not alter original verified metadata timing reset.

Direction baseline build terminalPASS. runtime/direction-input-before.exe
0f4c5b527817160dbdadec49d989292da3c71c151e171d156631d0a2cd5fe0cf
fails405/576 cases. Firstdivergence keyboardinputforces motion3->0 underplayer
control, original retains3. Independent8708 repeat toggle also differs.
F39 recorded pending; next implement only evidence-supported exactST changes,
add independent keylatch reset/save/legacy compatibility thenrerun originalmatrix.
Unit script movement-save14-unit.log live handle16699; awaitbeforeengineedits.
Github34/297/299/300/303 checkpointbodies and34/297/299/303 comments exactreadback
verified; new F39 willfollow withcorrectionmilestone. Save14 remainsbounded.

## F39 correction build in flight

Implementation checkpoint15f3b0299dc records F34-F38 plus F39 contradicted fixture.
Broader unit log movement-save14-unit.log PASS475 CxxTest+4 CE+62 Snatcher.
F39 source now separates _st10KeyDirection(8708), keyboardtoggles it and preserves
scripted ego motion, resetsonworldinit andego movecompletiononly. Native15 extension
STM2 is15bytes (old14 STM1 remains14bytes); legacy13registry remains265. Reader
supports12/13/14/15:12arrayorder,13controller/keyderivepublishedv12+emptyblock,
14keyderivesrecordedcontroller,15exactbothlatches+block. DOS stays11.
Build-direction-input-correction.log live handle70113. Do noteditenginesuntilterminal.
After success copyprivate runtime/direction-input-after.exe; run directiontool576
cases (nowcomparesall4 fields includingkey_direction); then movementpersistence
--original save-key-direction-original.json --legacy13 F27-identities-registration/
new-run/saves/cli-game.001 --legacy14 movement-save14-atomic-persistence/run/saves/
cli-game.003. Currenttool expects15,22memory/11diskguards,genuine13/14 upgrades.
Registrationtool updated15/280extension; restoretimingaccepts15. Mustrerun native
saves/intro/DOS/modern/bell andschedulerall448 aftercorrection. Originalnewsaveoracle
passed distinctcontroller7/key3/blockrect. Stationarycenter/mouse/joystick remain
separate; eightmappedarrowkeysarecurrentF39 matrix. Keepownerpathsuntouched.

## F39 final mapped result and current active build

Candidate857a534b7e2919886643118485a30de05ba6503acf16d9c5e08ce6713d75dbd5
runtime/direction-input-after.exe PASS576 mappeddirectioncases, versus189 valid
baselinefailures on0f4c. Initial405/288 aggregates excluded: originaldefault8582=0
maps fourcardinalscans+numericdiagonalchars, notPagekeys. Validmappedtool nowfeeds
rawcardinalscans andASCII9/3/1/7, normalizedCElogicaldirections; compareskeylatchtoo.
Noenginecorrectionwasbasedonunmappeddiagonalresults; receiptsNORMALIZATION-GAP.
Fresh448scheduler/3584frames, intro/hat/beach100,100/YM, bell/save-load2.93432s,
15persistence22memory/11diskguards,genuine13/14upgrade,genuine12upgrade/restart,
F2/F5/F7/F9/autosave/manual0/coldrestores,DOS11 allPASS. Intro32380/bell71025/
nativeregistration+saves+DOS49251 terminal. BroadunitafterF39 andmodernchooserdue.

Original relocation-search-order-original.json proves finite131203-check search
pastbytecounterrollover: opens(129,37),(129,166), originalreturns(129,37).
Four otherfinitecasesreturn6/40039/65537/65538checks. Far-only(158,167) andallblocked
arecensoredafter269108checks, noeternalnonterminationclaim. Originalnoroutinestubs.
Current build-relocation-search-baseline.log live28405 addsfixedrelocation_search
fixtureonly, nosearchproductionchange. Awaitterminal/copyprivatecandidate, run
 test_kq2_atarist_relocation_search.py --exe ... --game... --extra... --artifactsNEW
 --original ../validation/atarist-reconstruction-20261127/relocation-search-order-original.json
Thetooluses5sownedprocesstimeoutonblockedscene, recordsfailureandabortsONLYowned
hiddenCLIchild. Needcaptureactualcompiledlong-orderdifferenceandimpossiblehang,
thenSTbytecountercorrectionandboundedscan/safegeometricfallback, perauthorized
safehostboundaries. Keeporiginalreturnequivalence distinctfromcensoredsafetermination.
Original28f? bytecountdecrements, wordleglengthd7; zero byte means256 steps.
Likelycorrectionpreservebytecounts/wordwrap, cap262144steps thenexplicitfinite
rowmajoronscreensearch; ifnopositionkeepclampedvalidgeometricpose/direction0/
nonmovementflag ratherthanhang. Investigatecaller/graphics safety beforefinalizing.
DoNOTengineeditwhile28405buildlive. Noownerinstallationsorpublicproprietarydata.

F39 modernchooser andfreshunit475+4+62 PASS. Allknownnativehandles terminal.
Longfixture build28405terminalPASS; runtime/relocation-search-before.exe
29d9076313264ccf05645fc784d193982ebbecb53615d485f5c9f045c7d79b35
actualfinitepairedcase6 returns129,166 vsoriginal129,37 (first4finitepass).
Faronly158,167returnsCE (originalcensored), allblocked5timesout5s, ownedchildaborted.
F40recordedcontradicted. No buildlive now. Nextimplementbytecounter+boundedscan.
Hostguardresearch: GfxMgr::getPriority readsunchecked; priorityFromY indexesnegative.
STcheckPosition deliberatelymatchesoriginalnegative/signedwrappredicate, so downstream
checkPrioritymustrejectoffscreenbaseline/overflowwidthbeforememoryaccess; classify
safehostboundary. Spritebuildalreadyrejectspartialabove-top butrightguardusesHEIGHT
168insteadofWIDTH160; addSTintgeometryguard. DirectdrawCel usedbyaddToPicmustskip
SToffscreenpixels toavoidunsafeoriginalwrites. Qualifycontrolledclippingseparately.
GitHub34/297/299/301/303 F39commentsreadbackverified; priorcommit15f3b0299dc linked.

## F40 correction build active

F39committed20d6c8efb0a. Github34/297/299/303commitreference+F40beforecomment
readbackverified. Currentbuild-relocation-search-correction.log handle66481 live.
Onlychecks.cppproductionchange:STremainingcounterbyte,legsizeuint16, cap262144
movementsteps thenfinitesafeonscreenbaselinegrid. Ifnopoint, clampssuppliedpose,
prev=current,direction0,fDidntMove, restorespriority/water/trigger, no fabricated
motionnotification. Renderer/priorityunsafegeometryguards NOT yetimplemented.
Newsearchresultreadoutdirection/flags/previousXYsupportsstrongfallbackassertions.
DoNOTeditengineswhile66481live. Afterterminalcopyprivate runtime/relocation-search-
after.exe, run longsearchtool; mustpreservefiniteorig(129,37), terminateimpossible.
Strengthen test --check-safe-host for faronlyreturn158,167 andallblockedreturn0,37,
prev0,37,direction0,flags0x4005,water17/trigger23; originalcensorednotexactequivalence.
Then28480shapes/default1440relocation,448scheduler, core3069 etcnativeintegration.
F39source/release/ownerinstallsunchanged exceptprivatetestbinaries; alloldsrcdirty
preserved. Save15read12/13/14/15, ownerprofilesneverusedforwrites.

## F40 validated checkpoint

66481buildterminalPASS. runtime/relocation-search-after.exe
f325cdbd569256bf238ed13fcf5be9cfa09bd4b88a825518fcc6aee964a1d62d
PASSall5finiteoriginalreturns, paired131203-checkcase129,37. Faronlyhostfallback
158,167 andallblocked0,37/prevsame/dir0/flags4005/water17/trigger23 checked.
28480shapes,448scheduler/3584frames,3069core,CEkeys+saves,DOS11,bell-save-load
2.93357s,and475+4+62unitsPASS. Alllivehandles90748/5474/80396terminal; nobuildlive.
Originalcensoredscenesexplicitlynotreturn-equivalence. Safehostfallbackintentional.

Nextgeometry-safety-original.json producedbyneworiginal-onlytoolgeometry_safety_oracle:
20cases,nohelperstubs;8acceptednegative/signedwrapcasesreadoutsidepriority/row
arrays (y-1,-31 andx32767width2/49,auto/fixed). This independentlyconfirmsunsafe
originaladdresses; dosafeguards, keeppurecheckPositionpredicateequivalenceunchanged.
Nativeguardfixture/pre-fix safetycomparisonandclippingstillpending. Neworaclefile
untrackeduntilnextcheckpoint. Noenginegeometryguardimplementedyet. Seeprevious
sprite/getPriorityuncheckedresearch; scopeSTonlyandclassifyhostboundaryexplicitly.
Do notsettlehere:fullWP2room/resource/scheduler/graphicslifecycle remainsopen.
