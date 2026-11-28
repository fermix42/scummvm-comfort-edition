# Sierra Atari ST AGI V1 sound

CE uses its existing 2 MHz YM2149 emulator for Atari ST KQ2 V1. The PCjr
fallback used during the initial V1 gameplay pilot has been replaced. DOS V1
and later AGI sound paths retain their existing generators. This implementation
was recovered from the supplied KQ2 ST 1.0 interpreter, not from later Sierra
interpreters; other Atari ST interpreter revisions have not been verified.

## Original-driver evidence

The original `KQ.PRG` has SHA256
`7b39211f615672eb5efc027d0d192eb9b3c535b5f6278801fcfcacd432e1c51e`.
Addresses below are relative to its text segment, after the 28-byte PRG header.
The original binary and disk/music contents remain private.

| Routine | Address | Recovered behavior |
| --- | --- | --- |
| Start | `0x6652` | Find loaded sound, clear completion variable, read signed speed byte, set stream bounds and reset countdown |
| Update | `0x66fc` | Check end before countdown; consume one zero-terminated command row per speed interval |
| Stop | `0x6770` | Signal the completion variable immediately, request deferred silence |
| Silence | `0x3a14` | Clear volume registers 8, 9 and 10 on the next update |
| Translate | `0x48e8` | Convert SN-style bytes to YM tone, volume and noise writes |
| Register access | `0x4a38` | Read/write the selected PSG register, preserving interrupt state |
| Timer install/divider | `0x6962`, `0x69be` | Install logical vector `0x100`, call engine update every third interrupt |

The system timer vector runs at 50 Hz, so the sound update period is 60 ms.
The timer is independent of PAL/NTSC screen refresh. The timer-vector convention
is documented in the [Atari Compendium, GEMDOS vectors](https://info-coach.fr/atari/software/_development/Atari-Compendium.pdf).

The first resource byte is a signed row-delay multiplier, not a note. The first
row is processed on the first sound update. Zero and negative multipliers still
process at most one row per update. Empty rows consume their full interval.
The stream end is tested on every update, even when a countdown remains.

Tone latches retain the selected channel and low four period bits; continuation
bytes form `((value << 4) & 0x3ff) | low`, then add `period >> 3`. The original
ten-bit mask and integer rounding are retained. Before any tone latch, the
selector lacks the write bit, so continuation bytes leave the chip unchanged.
Latch state persists across sounds. Volume becomes `(~value) & 15`.

At the first enabled command in each row the mixer becomes
`(mixer & 0xf8) | 0x38`. Noise switches the mixer to
`(mixer | 0x1f) & 0xdf` and sets noise period to `31 - 8 * (value & 3)`.
Noise and its volume use YM channel C. This preserves Sierra's sharing of the
third tone/noise voice and its loss of periodic-versus-white noise distinction.
Muted commands still advance the stream and complete normally.

## Integration and verification

`engines/agi/sound_atari_driver.h` contains the bounded row interpreter and
register translator. `sound_atari.h` connects it to `YM2149::Config::create()`.
A 50 Hz chip callback divides by three; the emulated chip schedules callbacks
from generated audio samples. A mutex protects playback changes and inspection;
the driver owns a copy of the active resource. The original final-silence delay
is retained for both natural completion and explicit stop.

Read-only native inspection exposes generator name `atari-st-ym2149`, update
count, stream position, state (0 idle, 1 playing, 2 pending silence), write count
and FNV-1a hash of actual register/value writes since the last start.

The 12 CxxTest contracts use synthetic commands with expected results captured
from the original 68000 routines. They cover tones, all command bytes, noise,
muting, empty resources, zero/negative delay and deferred stop. The unit-test
build uses the required workspace script with `-UnitTests`.

For private corpus verification, install Unicorn with M68000 support in the
Python environment and run:

```text
python devtools/ce/agi_atari_sound_oracle.py --interpreter <private-KQ.PRG> --game <extracted-disk-directory> --output <private-output-prefix>
build-ce-tests/Release/agi_atari_corpus.exe <private-output-prefix>.bin
```

The oracle executes the original start/update/stop/silence/translation routines;
only register access is hooked to model PSG reads and record writes. The corpus
checker executes the production C++ driver and compares each write's tick,
register and value, plus completion and silence ticks. All 27 extracted sounds
match. Generated corpus files include game music and must remain private.

For actual engine playback, run `devtools/ce/test_kq2_atarist_intro.py` with
`--exe`, `--extra`, `--game` and a new `--artifacts` directory, using the same
paths as the [gameplay pilot](KQ2-ATARIST.md). It sends no input, waits for the
story to reach gameplay and checks the actual sound-0 trace: completion tick
650, silence tick 651, 652 writes, hash `2689502765`.

These are original-driver register/timing comparisons and emulated playback,
not an analog recording comparison against physical Atari hardware.

## Verified candidate — November 27, 2026

Executable SHA256:
`a02c0c72fda5ff52c322c34658db90406e434b65c0ae622a0f80e136595501e7`.
The required clean-environment Release build reports zero warnings and errors.
All 474 CxxTest cases, four CE CTest cases, 62 Snatcher CTest cases and five
strict-storage source checks pass. The unit build retains four existing
warnings in unrelated span/image tests.

Private evidence is under
`D:\Codex Projects\scummvm-private\native-cli-validation-local\kq2-atarist\implementation`:

- `corpus-results.txt`: all 27 resources, 6,639 register writes, exact matches
  to original-CPU traces, including completion and silence timing.
- `intro-ym-acceptance/summary.json`: unskipped rooms 97, 104 and 1, naturally
  reaching gameplay at completed cycle 968; original sound-0 trace matched.
- `ym-gameplay/summary.json`: animation, movement, parser, room transition,
  native save, fresh-process restore and continued movement.
- `v2-regression-ym-summary.json`: DOS AGI V2 startup and movement still pass.
- `ym-final-receipt.json`: exact source/executable identities, logs and disk
  hashes. Both extracted disks remain unchanged.

All native runs recorded zero visible process-owned windows. Owner-facing Test
and Release installations, profiles and saves remain unchanged. Detection stays
experimental; the earlier pilot's full-playthrough/data limitations still apply.

## Audible-output follow-up

The owner-facing Test executable was subsequently updated to this candidate.
After a report of silence, a new regression verified that translated tone
commands produce varying PCM through the actual YM2149 emulator and mixer.
All 475 CxxTest, four CE CTest and 62 Snatcher CTest cases pass. The audio-enabled
unit fixture is separate from the ordinary null backend, which has no mixer.

A private normal-engine run with hidden dummy video and Windows WASAPI output
at 44,100 Hz played the unskipped intro using this same executable. The owner
confirmed hearing it. The private process was then stopped. No production-code
or owner-profile changes were needed for this check. The ordinary Test launch
was not separately confirmed audible during this follow-up.

The opening title is silent. In the recorded unskipped run, music first began
in story room 104 at cycle 321, approximately 33 seconds after process start.
Skipping directly to gameplay skips that introductory music. Atari ST playback
is automatic for this detected edition; there is no separate Atari ST audio
device entry, and the music-device setting can remain Default.

Private receipt: `implementation/pcm-hardware-receipt.json`; unit build log:
`implementation/pcm-tests5-console.log`.

## Intro choreography and beach sound investigation

The owner subsequently reported a jump during Graham's return from the mirror.
This was a CE defect, not original Atari choreography. V1 `reposition` was using
its operand bytes as literal offsets instead of indexing script variables.
The original routine at text address `0x81c` reads both variables, saves the
previous coordinates and wraps each resulting coordinate to eight bits.
Executing that routine on a M68000 confirms `(33,82)` plus v24=253, v25=0
becomes `(30,82)`. CE's incorrect literal offsets produced `(57,107)`.
The V1 command now reads both variables. The native intro pilot checks that
the reverse/sit-down and hat views 163 and 166 stay at `(30,82)`.

The sound differences are present in this early edition's original scripts:

- Title logic 97 animates the large Graham sprite but never starts music.
- Story logic 104 loads sound 0 and starts it when v93, initialized to 250,
  reaches 75. This accounts for the delayed music; it is not a YM limitation.
- Beach logic 1 loads sound 25. None of the 123 readable logics starts sound
  25. The idle beach schedule (0, 1, 152, 101, global 102) has no command that
  plays coastal ambience. Logic 0's conditional sounds concern other actions.
  Thus the supplied Atari ST 1.0 edition does not request crashing-wave sound
  on its first beach screen. Its dangling logic 98 is not scheduled there.

This compares the supplied early Atari data with the later DOS behavior the
owner described; it does not establish that every DOS release behaves alike.
No title music or beach sound has been added to override the original scripts.
Private evidence: `implementation/reposition-original-contracts.json` and
`implementation/intro-beach-script-evidence.json`.

The corrected executable has SHA256
`21c486800bff2c52214a60ef48703895bf098cf3d3765368ce38028c745490fa`.
Its clean-environment Release build passes with zero warnings/errors. The full
intro now reaches gameplay at cycle 1030, with views 163/166 at `(30,82)` and
the original sound-0 trace unchanged. Movement, parser, room transition, native
save/cold restore and DOS V2 movement regressions pass. A separate 180-cycle
idle beach run records no sound starts or YM writes. The existing Test executable
was refreshed and its profile hash preserved; Release remains unchanged.
Private receipt: `implementation/reposition-final-receipt.json`.

## Original timer and console correction

The subsequent original-emulator comparison confirms that Atari ST V1 uses
60 ms timer ticks and two ticks per Normal game cycle (120 ms). CE's previous
100 ms cycle made animation advance too quickly relative to the independent
YM2149 sound driver. The clock correction leaves the original register stream
unchanged. The live Hatari measurement and native timing test are documented
in [the V1 prompt and clock comparison](KQ2-ATARIST.md#original-prompt-and-clock-comparison).
The user also confirmed that the original emulator's bell animation and tone
are synchronized; the earlier CE bell-navigation pilots did not reach the
church and are not timing acceptance evidence.

The same candidate restores V1's built-in `> ` prompt, command echo and
scrolling four-row console. Historical executable hashes and timings above
refer to their respective earlier candidates.

## Bell animation inhibit defect

The timer correction alone did not fix the reported bell mismatch. Direct
keyboard navigation to room 5 now supplies actual bell evidence: the prompt
candidate advances view 119 once every eight game cycles (about 0.96 seconds),
although the resource requests four. `setCel()` sets `fDontUpdate` in V1, and
the automatic animation path retained it, suppressing every other advance.

The original internal animation routine calls the raw cel setter at text
`$12c2` and clears the inhibit bit at `$12ca` (`andi.w #$efff,$3c(a5)`). CE's
V1 automatic advance now clears the bit after setting the cel. Script-driven
cel changes retain their existing inhibit behavior. V2/V3 are unchanged.

The original interpreter in the custom Hatari CLI advances each bell cel in
about 0.48 seconds and starts successive rings on alternating cels 0 and 6.
Private raw RAM samples, PSG writes, WAV and settled church screenshot are in
`tools/hatari-cli/validation/bell-original3`; `bell-comparison.json` summarizes
that capture. `implementation/bell-direct-before/measured-defect.json` records
the CE defect. These direct observations supersede the failed navigation
pilots described above.

`devtools/ce/test_kq2_atarist_bell.py` enters room 5 at Normal speed and samples
30 seconds of real execution. It checks four game cycles per cel, approximately
2.88 seconds per half swing, and repeated sound starts on cels 0/6. No script,
game-state or sound-resource replacement is used.

The animation-only candidate exposed a second defect: independent wall-clock
logic timing and audio callbacks caused a sound restart every 25 game cycles,
instead of the original 24, producing progressive phase drift. The original
`$399e` interrupt increments the script timer and processes the PSG driver
before returning to the main loop. The ST driver now publishes a monotonic
timer count after processing sound completion, including ticks while idle.
ST V1 scheduling reads that shared count; a missing audio mixer retains the
wall-clock fallback. The counter survives sound restarts and is sampled when
resetting game timing after startup/restore. The bell pilot additionally
requires exactly 24 game cycles between successive sound starts.

Final shared-clock executable SHA256:
`9ed7fb3dade4a3e7f8d28b30f765908fdacb1881481b5d0d5ed5c3e3d49d44b4`.
The clean-environment Release build passes with zero warnings/errors. A fresh
30-second bell run records four game cycles per cel, 24 cycles per ring, and
ten successive ring starts alternating cels 6/0 without drift. SDL dummy audio
consumption runs slightly slower than real time on this host (mean cel 0.489 s);
the sample-clock relationship is exact. Full unskipped intro, original YM
register trace, parser/movement/room transition, native save/cold restore,
prompt/scrolling, DOS V2 movement and five strict-storage checks pass.
The existing Test executable was refreshed, preserving its profile and 142
save files. Release was unchanged. Private receipt:
`implementation/bell-shared-clock-final-receipt.json`.
