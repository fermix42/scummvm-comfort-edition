# King's Quest II Atari ST — AGI v1 pilot

The [whole-interpreter fidelity audit](AGI-ATARIST-FIDELITY-AUDIT.md) records
confirmed remaining movement, parser, distance, room-entry, palette and missing
command differences. The pilot results below do not establish full fidelity.

The extracted Atari ST **VERSION 1.0** release now reaches gameplay in CE.
Detection remains **experimental** (`ADGF_UNSTABLE`), consistent with the existing
AGI v1 booter entries. This is not full-game or original-hardware qualification.

Issue: https://github.com/fermix42/scummvm-comfort-edition/issues/34

## Extract and add the game

From the consolidated source checkout:

```powershell
python devtools/ce/extract_kq2_atarist.py `
  'Z:\eXoScummVM\Downloads\investigate\king_s_quest_ii_-_romancing_the_throne_sierra_on-line.zip' `
  --output 'D:\Codex Projects\scummvm-private\native-cli-validation-local\kq2-atarist\new-extraction'
```

The destination must be empty. The extractor writes `kq2st1.img`, `kq2st2.img`
and `extraction.json`. Add the directory containing **both** images in the new
CE build. These are raw Atari ST disk contents, not a DOS conversion. Fixed
names, sizes and both leading-5000-byte MD5s are required for detection. Disk A's
signature includes Atari executable bytes, avoiding identification as a DOS
booter merely because its resource layout is similar. No game script is patched.

The supplied sector-only Pasti STX v3 files contain 79 complete logical side
tracks and an explicitly empty final record. The converter pads that unused
last track to the loader's 368,640-byte size and verifies that no referenced
resource needs those padded bytes. It rejects fuzzy data, descriptor-based
encodings, duplicate/truncated tracks and unexpected layouts. It is deliberately
not a general STX converter and never overwrites an existing extraction.

Disk B starts with AGI resources, not a filesystem. Its failure to mount as an
ordinary disk therefore did not establish a bad dump. The first disk's INITDIR
locates the object list, plain v1 dictionary and four resource directories.
Packed references contain volume, cylinder, sector, head and byte offset;
volumes 0/1 use disk A and volume 2 uses disk B. The existing booter loader can
read these images without an STX reader inside the engine.

There are 124 logic, 101 picture, 186 view and 27 sound references. 437 of the
438 references point to bounded resources with valid headers. Logic 98 points
into picture data at volume 2 offset 140844. The converter preserves and reports
that dangling pointer. All 123 other logic resources decode successfully, and
none directly calls, loads or enters logic 98. This does not exclude indirect
references or prove complete-game integrity.

## Engine behavior

The earlier extraction-only probe decoded messages but stayed on a black screen
in room 97, reporting `STUB: NewRoom(97)`. Its historical executable, temporary
patch and receipts remain in the private evidence directory. Those observations
are not evidence for the current implementation.

The original Atari `KQ.PRG` was disassembled, and selected original routines were
executed in Unicorn's M68000 CPU emulator. Six recorded contracts cover numeric
variable access, the increment limit of 250, persistent logic loading, exclusive
`call`, room-entry variable updates and view timing initialization. Resource,
OS and display helper calls are stubbed in those small routine tests; this is
not an Atari emulator playthrough or graphics/audio fidelity comparison.

The implementation provides:

- V1 system-variable/flag slots while retaining raw numeric script operands.
  V2 clock, computer, monitor and volume initialization no longer overwrite V1
  script variables. Named enum overloads distinguish engine access from bytecode.
- A persistent cycle schedule: main logic, room logic, loaded local logics and
  a global logic. `call` selects an exclusive script; room changes replace the
  room schedule, set v13, and restore input and ego animation.
- V1 view countdown initialization, motion/cycle completion variables and
  original fixed controller bindings, including F3/F5 and Tab.
- Correct dictionary word lengths, parser acceptance, variable room destinations,
  priority from variables, text/graphics switching and opcode 55's text clearing.
- Immediate picture presentation and nonblocking V1 print output beneath the
  picture, with paging only when the four text rows fill.
- The [original Atari ST V1 sound behavior through YM2149](AGI-ATARIST-SOUND.md).
  The initial pilot used the DOS V1 decoder as a temporary fallback; the
  later-format Sarien decoder cannot read these resources.
- Save format 12 for V1's logic schedule, exclusive/global selection and speed.
  V2/V3 still write format 11. Earlier incomplete V1 saves are rejected rather
  than silently restoring the wrong room's scripts. Profiles/saves are preserved.

The interpreter selection uses the existing 0x1120 AGI v1 command family. This
is not an identification of the Atari interpreter's precise revision. Debug-only
opcodes outside the tested game paths still need separate qualification.

## Reproduce the native pilot

Build only with the workspace clean-environment script:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File 'D:\Codex Projects\scummvm-private\run-build-release-cleanenv.ps1'
```

Then run against the extracted disks in a **new** disposable artifacts directory:

```powershell
python devtools/ce/test_kq2_atarist.py `
  --exe 'D:\Codex Projects\scummvm-private\scummvm-ce-2026.4.0-consolidated\build-scummvm\Releasex64\scummvm.exe' `
  --extra 'D:\Codex Projects\scummvm-private\scummvm-ce-2026.4.0-consolidated\dists\engine-data' `
  --game 'D:\Codex Projects\scummvm-private\native-cli-validation-local\kq2-atarist\game' `
  --artifacts 'D:\Codex Projects\scummvm-private\native-cli-validation-local\kq2-atarist\implementation\new-pilot'
```

The runner uses real keyboard events, production resource decoding and native
save/restore dialogs. It checks title/version, animation, movement, parser output,
the room 1-to-2 transition, a native save and a fresh-process restore with the
same ego position, logic schedule and speed, followed by more movement. It also
checks that the V2 clock does not alter v13 or the maximum score after 30 cycles.

Read-only native inspection adds `inner_loop` (`-1` when inactive), `last_print`
and `print_serial`. V1 also exposes the first 32 raw variables and the scheduled
logic list. `time_delay` is V1's internal speed level, not its script variable 10.
No game-state mutation or arbitrary script execution command was added.

Private evidence is in
`D:\Codex Projects\scummvm-private\native-cli-validation-local\kq2-atarist`.
Its `implementation` directory retains per-executable JSONL transcripts, native
screenshots, original-routine contracts, build logs and run summaries. No game
assets or executables are checked into the source repository. Owner-facing Test
and Release installations, profiles and saves have not been refreshed.

## Initial V1 candidate — November 27, 2026

The later [YM2149 candidate and fresh test receipts](AGI-ATARIST-SOUND.md)
supersede this initial candidate's sound fallback. The receipts below describe
the earlier executable only.

Executable SHA256:
`e49a9301d5418fd4e7aae1723c0300b4c7f6c7ee1b7e190dcda2a247109ec82e`.
The clean-environment Release build passed with zero warnings/errors. This
workspace also contains pre-existing unrelated local changes; the private
receipt records the AGI source hashes and the executable actually tested.

- `implementation/acceptance6/summary.json`: startup/version, animated and drawn
  Graham, keyboard movement, the actual tree-description parser response,
  room 1-to-2 transition, native save, cold-process restore and continued movement.
- `implementation/passive-intro-final-summary.json`: no input or intro skipping;
  rooms 97 and 104 progressed naturally to room 1 at completed cycle 968. Music
  playback was observed and the process exited cleanly. Seven printed narration
  resources were observed during this run.
- `implementation/cli-detection-results.json`: normal `--detect` recognizes the
  complete pair as Atari ST 1.0. A missing disk and a changed disk-A signature
  are rejected. These are detector checks, not attempts to launch incomplete data.
- `implementation/v2-regression-final-summary.json`: DOS AGI v2 KQ2 still reaches
  gameplay and responds to movement. The existing `agi-v1-sound-final` CGA
  reference comparison checks 51,452 background pixels with zero mismatches.
- Four synthetic extractor tests, original-image order/overwrite checks, six
  original M68000 routine contracts and five strict-storage source checks pass.
  The extracted images still match their manifest's complete SHA256 hashes.

Every native CLI observation recorded zero visible process-owned windows.
`implementation/final-receipt.json` links the per-executable evidence. Earlier
failed/provisional attempts are retained separately. A full playthrough,
original-hardware timing/audio fidelity, and every debug-only opcode remain
outside this pilot. The supplied disk's dangling logic-98 pointer remains a
known data limitation; detection is intentionally experimental.

## Original prompt and clock comparison

The original ST interpreter supplies its own `> ` prefix and underscore cursor;
it does not obtain the prefix from V2's script string 0. CE now retains the
entered command and reply in the four rows below the picture, draws the next
prompt below them, and scrolls when those rows fill. A new room or restored game
starts with a fresh console. Intro text remains visible while input is disabled.

`devtools/ce/test_kq2_atarist_prompt.py` compares the prompt glyph against a
screenshot from the original interpreter running in the custom Hatari CLI.
It checks editing, retained command/reply text after another key, scrolling,
room reset and Normal-speed timing. The ST ROM's underscore is seven pixels
wide; CE's existing font uses eight. Private original screenshots are under
`tools/hatari-cli/validation/prompt-interaction-reference`; the passing CE
receipt is `implementation/prompt-acceptance4/summary.json`.

Live original-emulator measurement over 600 screen frames records 167 logical
timer ticks and 84 game cycles with speed threshold 2. This confirms a 60 ms
timer and 120 ms Normal game cycle. CE previously used 100 ms. The correction
is restricted to Atari ST V1; the native test measures 30 cycles in 3.600 seconds.
Original clock receipt: `tools/hatari-cli/validation/clock-reference/clock.json`.

The prompt/clock executable SHA256 is
`2eb958685444758494a382344a82f60580b9dc22d9b50962ccdaf7a3e350f967`.
Its clean-environment Release build passes with zero warnings/errors. Fresh
native checks pass for the full unskipped intro and original YM register trace,
movement/parser/room transition, native save and cold restore, and DOS V2
movement. Five strict-storage checks also pass. The existing Test executable
was updated; its profile and all 142 save files were preserved. Release was
unchanged. Private receipt: `implementation/prompt-final-receipt.json`.

## Chapel paging and command echo

The owner's `ce-20261127-190036-263244-1` dump exposed a four-line boundary
error: the complete chapel description filled the console, then prompt drawing
immediately discarded its first line. Full final pages now wait for a key
before making room for an interactive prompt. Automatic intro text, where
input is disabled, retains its existing non-blocking behavior. Earlier full
pages of longer messages already use the same acknowledgement mechanism.

The missing final `r` in `open door` was a separate redraw defect. After
clearing and repainting history, `inputEditOn()` backspaced over its last
character while trying to remove the old cursor. A fresh console redraw now
enters edit mode without that stale-cursor backspace. Normal key editing
retains its existing cursor removal.

The original interpreter capture at
`tools/hatari-cli/validation/console-original9` shows the intact command echo
and the full chapel page held until acknowledgement. The native regression
`devtools/ce/test_kq2_atarist_console.py` navigates to the door, compares the
typed/echoed `r`, enters the chapel, and verifies the description pixels and
game cycle remain unchanged for 1.2 seconds until a new key is sent. Screenshots
were visually compared with the original page; this is not a pixel-identical
font claim. CE's existing font differs from the original ST font.
Fresh direct evidence: `implementation/console-pages/summary.json`.

Executable SHA256:
`8f6842de76c1a4869a1f2857e2fc2433300530c5c06a0a99b6ddde6be9bc9b86`.
The clean-environment build passes with zero warnings/errors. The direct
chapel/echo test, prompt editing/scrolling, unskipped intro with unchanged YM
trace, movement/parser/save/cold restore, and five storage checks pass. Test
was updated in place with its profile and 142 save files preserved; Release
was unchanged. Receipt: `implementation/console-pages-final-receipt.json`.

## CE key bindings and autosave

At the owner's request, Atari ST V1 CE uses F2 to recall the preceding command,
F5 to save, F7 to restore and F9 to restart. Tab retains inventory. These CE
bindings supersede the earlier fixed F3/F5 mapping in this document.

V1 runtime Save/Load availability now uses the enabled prompt and safe engine
state instead of the later AGI menus-accessible flag. Intro, active dialogs
and partially executed interpreter cycles are excluded. This also enables
the framework's periodic autosave, using the configured interval. The existing
owner Test profile uses 300 seconds; no settings change is required.

Slot 0 is reserved for autosave. Both original and ScummVM save choosers
exclude/protect it, and the manual save APIs now reject writes to slot 0 even
when invoked directly. Restore still permits slot 0. Existing save files are
not migrated or overwritten by installation. An existing non-autosave in that
slot retains the framework's normal overwrite warning.

V1 sound playback itself is not serialized. A pending sound-completion variable
is marked complete in the saved snapshot, allowing looping scripts to restart
sound after restore. Live variables and playback are left untouched by saving;
the save format remains V1 version 12 (V2/V3 remain version 11).

`devtools/ce/test_kq2_atarist_saves.py` exercises all four keys, disables saving
and loading during the title, waits for a real periodic autosave in slot 0,
rejects a manual overwrite, creates a manual save in slot 1, and cold-loads
both a normal save and the autosave. It uses a two-second interval only in its
disposable test profile. The bell pilot's `--check-save-load` additionally
checks that saving does not interrupt the bell and restoring restarts it.

Validated executable SHA256:
`d6fa183dc71186e485b2b91f14072e79c309a18e779c3d017fc3fe9bb1195f37`.
The clean-environment build passes with zero warnings/errors. Fresh receipts
are `implementation/save-autosave/summary.json`,
`implementation/bell-save-autosave2/summary.json` and
`implementation/v2-regression-save-autosave2-summary.json`. The DOS test also
checks save/load APIs and the unchanged version-11 save format. Five storage
checks pass. Test was refreshed with its profile and 142 save files preserved;
Release was unchanged. Installation receipt:
`implementation/save-autosave-final-receipt.json`.

The owner subsequently showed that the modern list chooser still offered an
empty slot 0. The backend guard was insufficient UI coverage: AGI now declares
its writable slot policy explicitly (1–999), and an empty autosave descriptor
has a real slot ID and label. The modern chooser displays `Autosave [Reserved]`
and disables Save for that row, whether empty or occupied. No global chooser
behavior was changed.

`devtools/ce/test_kq2_atarist_modern_slots.py` opens the production modern list,
selects slot 0, checks that activation leaves the dialog open without creating
or changing a file, then actually saves to slot 1 through that chooser and
loads it. Both empty and occupied autosave cases pass. The native original
chooser/key/periodic-autosave/cold-restore pilot also passes again. Executable:
`3c789c879c537eef0432c5fad00cc6d4c5bc04f6e500274fd7c132f9cadf551e`.
Clean build: zero warnings/errors; five storage checks pass. Test was refreshed
with its profile and 142 saves preserved. Private receipts:
`implementation/modern-slot-zero3/summary.json` and
`implementation/modern-slot-zero-final-receipt.json`.
