# Native Macintosh SCI music options

CE exposes the existing Macintosh SCI16 synthesizers in the Music device
selector for compatible Macintosh games:

| Selection | Configuration ID | Existing mixer mode |
| --- | --- | --- |
| Macintosh (Authentic) | `mac_sci_authentic` | `kModeAuthentic` |
| Macintosh (Enhanced) | `mac_sci_enhanced` | `kModeHq` |
| Macintosh (Enhanced Stereo) | `mac_sci_enhanced_stereo` | `kModeHqStereo` |

Automatic selection uses Enhanced for SCI0 and Enhanced Stereo for SCI1,
including SCI1.1. These retain the upstream quality defaults. Explicit
`adlib` continues to select the native Macintosh driver with the previous
version-specific quality default. No existing configuration needs conversion.

The normal configuration lookup applies: command-line/transient settings,
then the game's setting, then the global setting. A per-game automatic
selection requests that game's native default even when the global preference
is explicit. An absent game setting inherits the global preference. The
normal options dialog saves the registered device ID in `music_driver`;
labels and translated text are not configuration keys.

The devices use distinct non-MIDI music types, one supported-device flag and
one GUI capability. Only the Macintosh SCI16 detection options advertise that
capability. The options dialog requires it explicitly, including for games
whose ordinary music-device list is unrestricted. These entries are hidden
in global options, other engines and SCI32. Existing Macintosh devices used
by other engines keep their original identity and behavior. MT-32 and other
supported MIDI devices remain available; DOS AdLib, Amiga and Atari ST paths
retain their previous selection behavior.

Both Macintosh drivers already instantiate the shared `Mixer_Mac` template
and implement its callbacks for all three modes. Authentic uses its existing
11127 Hz mono path; Enhanced uses the host mixer rate and interpolation;
Enhanced Stereo additionally uses the existing stereo mixing path. SCI0 does
not supply per-voice panning, so its Enhanced Stereo selection uses the
mixer's centered channel defaults. SCI1 supplies channel panning. Exposing a
stereo mode does not invent stereo positioning for SCI0. Instrument loading,
sample padding, synthesis, timing, voice allocation and resampling are unchanged.

## Focused validation

The native CLI audio runner accepts both the existing SCI0 controls and a
SCI1 Castle of Dr. Brain control, with `--music-driver` selecting any exposed
mode, automatic, legacy AdLib, or software MT-32. `--extra` can identify an
existing ROM directory for MT-32 checks. It records normal mixer output in disposable
owned test roots and checks selected type, initialized sound state, nonzero
samples where music is enabled, clean shutdown and capture overwrite rejection.

For these controls, native `launch` also accepts `music_driver:"configured"`
to omit the command-line music override and exercise saved per-game/global
preferences. It validates the effective saved choice against the same bounded
in-process device list before launch. `mt32` additionally permits testing the
existing software MT-32 emulator when its required ROMs are installed; external
MIDI ports remain rejected by this isolated controller.

Qualification on November 29, 2026 used the Windows Release x64 candidate:

- Release rebuild from a clean baseline completed with zero warnings/errors.
  The first rebuild exposed an option-macro composition error; the corrected
  detection target and final executable built successfully.
- All ten native audio cases passed: Hoyle I (SCI0) and Castle of Dr. Brain
  (SCI1), each with automatic, legacy AdLib and all three explicit modes.
  Each initialized the expected driver, produced nonzero PCM, exited cleanly
  and preserved its existing capture when a second recording was rejected.
- All 24 configuration cases passed two process launches each: absent/global
  automatic defaults, each global native mode, per-game native overrides,
  legacy AdLib, per-game automatic over an explicit global preference, and
  transient override followed by restoration of the saved preference.
  Registered IDs and saved native/MIDI GUI capabilities were verified.
- Software MT-32 initialized and produced nonzero PCM in both controls using
  installed ROMs, through saved global preferences and explicit CLI selection.
  External physical MIDI hardware was not exercised.
- DOS, Amiga and Atari ST Hoyle I retained their AdLib-selected driver paths,
  produced nonzero PCM and exited cleanly. Their saved GUI capabilities did
  not advertise the new native Macintosh choices.
- CE changed-line standards and all five portable-storage contracts passed.

Captured PCM is mixer-output verification, not a human listening test or
original-hardware fidelity comparison. The device menu is checked through
registration, saved detection capabilities and source inspection; no desktop
automation is used. This is bounded startup/audio/configuration qualification,
not an exhaustive title matrix or gameplay playthrough. SCI1.1 eligibility is
source-inspected; the runtime SCI1 control is SCI1 late.

The tested source includes unrelated pre-existing local Mohawk changes. They
are excluded from this feature commit. No owner installation, release, push or
merge is included in this qualification. Detailed receipts stay private.
