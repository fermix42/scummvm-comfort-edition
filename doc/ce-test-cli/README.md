# Native gameplay test CLI

The Windows Release executable has an opt-in JSON-lines controller. Normal
launches do not activate its transport, renderer settings, event injection or
inspection. There is no socket, shell command, arbitrary file-write command,
Lua evaluator, memory editor or achievement-award command.

Read [RESULTS.md](RESULTS.md) for tested capabilities and limitations. A capability
being implemented does not imply that its runtime pilot has passed.
The edition-specific production paths are explained in [MI4.md](MI4.md).
Engine save/load work must follow [the CE save-slot policy](SAVE-SLOT-POLICY.md),
including its integration checks and documented engine exceptions.

## Start and isolate

Create an **empty, disposable, absolute directory**. Run the normal executable
with redirected stdin/stdout (pipes are required):

```text
scummvm.exe --test-cli --test-root=D:\Tests\new-case --extrapath=<engine-data directory>
```

The controller emits `{"ok":true,"event":"ready","protocol":"ce-test-cli/1"}`.
Only its owned directory can be reused for a cold restart. Each directory holds
one asset identity, `profile.ini`, `saves/`, engine log and an ownership marker.
The game data directory is read by the normal engine. Keep it separate from the
test root. Do not point a test at an accepted profile or save directory.
The generated disposable target disables the optional first-run MD5 dialog
(`check_gamedata=false`) and unstable-game warning using existing preferences;
these gameplay pilots are not game-data integrity tests. Explicit test quit
confirms CE's interactive exit prompt without completing/abandoning the session.

The engine-data directory must include the upstream `monkey4-patch.m4b` for MI4.
It must contain trusted engine resources, not replacement game scripts.
DLLs must accompany the executable, as in the normal portable package.

On MSVC builds, test CLI processes route C runtime assertion reports to stderr
and disable interactive abort reporting. These failures still terminate with a
nonzero exit status; the controller must retain stderr and treat the run as failed.
An abort may provide no diagnostic text. This reporting policy is enabled only
for `--test-cli` launches.

For software-audio qualification, `launch` accepts `music_driver:"adlib"`
(the default remains `"null"`). These two in-process choices are accepted;
SCI's existing Amiga/Macintosh selection uses its platform synthesizer for the
AdLib choice. Add `--test-audio=record` at process startup to use SDL's disk
audio sink and capture the normal mixer output in the fixed owned-root file
`audio.raw`. An existing capture is rejected before startup. The SDL sink writes
raw signed 16-bit samples using the configured mixer rate and channel count
(normally 44100 Hz stereo); inspect the bytes and driver selection before
claiming an audio pass. Recording does not establish original audio equivalence.

MacVenture's read-only `macventure_frames` command returns bounded scene hashes
observed at engine refreshes. Adjacent identical scenes share a record with
first/last wrapping backend milliseconds and a refresh count. Bounds identify
the visible main-window rectangle; pixels are canonicalized as black=1 and
other palette indices=0 before MD5 hashing. At most 512 scene transitions are
retained. A truncated result or rejected observation must not be treated as
complete coverage. The observer runs only in test-CLI sessions, retains no asset
images, and does not measure direct backend overlays or physical display timing.

MacVenture's read-only `macventure_objects` command returns object IDs and their
decoded names for normal-input route discovery. It rejects inventories larger
than 2,048 objects and limits each name to 256 characters. It does not select
objects, execute game commands or alter game state. Names come from game data;
keep raw responses private when using restricted inputs.

For focused Amiga certificate tests, `macventure_certificate_fixture` opens the
normal certificate presentation from an idle, saveable state. It loads the
installed certificate resource and accepts normal mouse/keyboard input. It
does not execute the winning script, change world data or award completion;
its response explicitly reports `gameplay_completion:false`. Saves and loads
are unavailable while the presentation is open. This opt-in component fixture
does not establish winning-route or ending-transition coverage. Close the
isolated process normally after checking editing or PDF export.
The Macintosh Hoyle I/II, SQ3 and Castle of Dr. Brain controls additionally
accept `"auto"`, `"mac_sci_authentic"`, `"mac_sci_enhanced"` and
`"mac_sci_enhanced_stereo"`. Their `"configured"` choice omits the command-line
music override, validates the saved preference against the bounded internal
device list, and exercises normal per-game/global configuration lookup. `"mt32"`
selects the existing software emulator when its required ROMs are installed.
External MIDI ports remain rejected by the controller. See
[native Macintosh SCI audio options](../ce-development/MACINTOSH-SCI-AUDIO.md)
for defaults, compatibility and verification boundaries.

SCI exposes read-only version/feature selections, the complete kernel-name
table, script/display dimensions, current room, bounded raw globals, menu
entries and selected music type. It also reports cached feature decisions,
room identity, control eligibility, display color count and bounded sound-track
state. In 480x300 mode, `map_query_checks` and `map_query_mismatches` compare
script queries with independently mapped physical visual/priority/control reads
without modifying the maps. `text_draws` is a history of up to 32 text draws,
not a list of currently visible dialogs. `actors` is the last completed animation cast;
it can persist after an animation ends and does not establish actor liveness.
Use observed script state and actual action results for gameplay assertions.

The three early Macintosh SCI targets additionally expose `mac_application`:
the surrounding surface and content origin, live application-menu item states,
and active editor bounds/selection flags plus bounded editor text (256 bytes,
retained only while the CLI is active). These are read-only observations for
normal mouse/keyboard integration tests. Content coordinates remain separate
from application chrome. `test_sci_mac_application.py` exercises the rendered
application interface through actual input, without assigning game state.

Their `save_policy` observation reports the disabled autosave slot, current
save availability and bounded manual-slot permissions. The opt-in logical input
`save_policy_probe` accepts operation `manual`, `automatic`, `script` or `load`
and slot -1/0/1/99/100. It calls the production entry point to test backend
rejection independently of the generic CLI slot filter; successful snapshot
writes require a saveable game state. It supplies no path or memory mutation.
See [save policy](SAVE-SLOT-POLICY.md) and `test_sci_mac_save_policy.py`.

Achievement HTTP transport is blocked while this mode is active, independently
of configuration. No test protocol operation grants achievements. Local game
events still use the normal CE pipeline. There is no live synchronization test.

## Protocol

MacVenture exposes a bounded read-only snapshot through `inspect.adapter`
(including pending input gestures, active audio and script audio waits):
room identity, command selection and suspension flags, pending queue counts,
random-source state (`random_seed` and `random_kind`: 0 for legacy CE saves,
1 for Macintosh random words in fresh sessions),
signed 16-bit globals and object attributes, and the existing script-frame,
recent-call and text histories. Resource-driven arrays are limited to 2048
objects, 1024 globals and 64 attributes; larger inputs return `inspection_limit`.
These observations do not execute scripts or change interpreter state. Use
normal mouse/keyboard input and bounded polling; `advance` is not implemented
for MacVenture. Individual runtime observations do not establish interpreter-wide
equivalence or complete gameplay coverage.

The focused `devtools/ce/test_macventure_interactions.py` regression accepts
`--exe`, `--data`, a fresh `--root` and `--game`. It exercises real controls,
speech editing, submit/cancel and cold snapshot restoration. Installed data is
required; no game assets or reference fixtures are bundled. Passing this contract
does not qualify complete gameplay or original-interpreter fidelity.

`macventure_coverage` is a read-only MacVenture command in this opt-in controller.
It reports cumulative per-opcode dispatch counts, instruction-offset bitmaps and
actual branch decisions for the current engine instance, retaining observations
across game loads/restarts.
Each hexadecimal bitmap byte uses bit 0 for the first offset in that group of
eight. IDs may span 0–65535; at most 4096 script maps, 65536 offsets per script
and one MiB of bitmap payload are retained. Counts continue after bitmap
clipping. `branches` records each observed branch site's opcode, fall-through
offset, signed target and saturating `taken_count`/`fallthrough_count`. Decisions
come from execution, including a zero displacement whose two destinations
coincide. Failed operand/condition reads and failed taken branches do not count
as successful decisions. An untaken target is not validated by observing its
fall-through outcome.

Branch observations have a separate one-MiB payload budget and a 16384-site cap;
`branch_record_bytes` charges each record and its key, not allocator overhead.
Existing-site counters continue after the budget clips new sites. The script
and site caps also bound map metadata. `dispatch_truncated` and
`branches_truncated` report the respective clipping; `truncated` combines them.
Repeated reads do not execute the VM or reset coverage. Observed outcomes do
not establish unobserved reachability, original behavior or complete gameplay.
Normal play does not collect them.

Its `interface` snapshot reports actual window bounds/visibility/focus, command
bounds and menu entries with enabled/checked states and shortcuts. It caps output
at 64 windows, 32 controls, 16 menus and 64 entries per menu, with truncation flags.
The snapshot also reports console font/size, console scroll position, inventory
scroll origins, bounded window stacking order, `save_allowed` and pending
sound-queue length. While the certificate is open, `interface.diploma` reports
the name-field bounds, clipped insertion-caret bounds and current blink phase.
These are presentation observations, not a font or printed-output qualification.
The
inspection and Shadowgate save-boundary tests exercise this observation contract
and coherent snapshot integration; neither is full-game qualification.

The certificate's Print button exports a monochrome PDF to the portable save
folder as `<target>-certificate-00000.pdf`, selecting the first unused number.
The PDF fits the rendered certificate proportionally within half-inch margins
on a landscape Letter page, without the insertion caret or a physical-printer call.
It uses the ordinary managed save-file path and reports success only after
finalizing the file. Landscape fitting is an owner-approved CE presentation
deviation. This is a CE print-to-file equivalent; per-title name-font,
page-presentation and original-output qualification remain separate requirements.

SCUMM exposes read-only room, cursor and input state, the first 512 global
variables, the first 32 room variables and active script slots with their
execution offsets. These bounded VM observations support native input tests;
they do not provide script execution or state mutation. A running script or
room number alone does not establish that a gameplay objective was completed.
Its `advance` boundary counts completed SCUMM main-loop iterations. Treasure
Hunt additionally reports disc, transition/save eligibility, current script,
movie frame, cutscene depth, player availability and the manual slot-0 policy.
See [Treasure Hunt](TREASUREHUNT.md) for layout and qualification scope.

Living Books provides read-only `inspect.adapter` fields for mode, page,
subpage, phase, cursor visibility, key binding count, focus, rollover, and item
identity, bounds, loading/enabling/visibility, dragging, playback and timeline
position, active animation sound resource (`65535` means none), and elapsed
source sample frames. Standalone sound items also report active resource/sample
progress and `sound_starts`, the count of successful playback starts.
`uninitialized_draws` counts visible animation draws before
first-frame initialization. `render_history` retains the last 64 redraws with
page/phase, serial/time and drawable animation IDs, allowing tests to check brief
layer gaps between inspection requests. Selected Cat activity variables are
exposed for assertions. There is
no script evaluator or direct page/state mutation; tests navigate with ordinary
keyboard and mouse events. `advance` is not implemented for this engine, so use
bounded polling of inspected state. See
[the Cat qualification notes](../ce-livingbooks/CAT-IN-THE-HAT.md) for scope.

Send one UTF-8 JSON object per line. Requests can carry an `id`; replies echo it.
Errors have `ok:false` and an error code. Unknown/unsupported commands are
recoverable. Failed assertions and bounded waits make the final exit status 2.
Startup/usage errors return 64. Engine initialization failures emit
`engine_start_failed` with the actionable error message and exit with status 2
without opening an unattended modal dialog. If launch was already acknowledged,
this is an unsolicited error without a request ID. Ordinary interactive error
dialogs remain unchanged outside test CLI mode. Production diagnostics go to
stderr/the isolated log, never the JSON response pipe.
Maximum request line is 64 KiB; maximum nesting is 32. Requests are serialized.

| Command | Fields and behavior |
| --- | --- |
| `capabilities` | Protocol and command inventory, including the lifecycle boundary |
| `macventure_coverage` | MacVenture-only read-only dispatch counts, bounded offset bitmaps and taken/fall-through branch decisions |
| `launch` | `engine`, `game`, `platform`, `path`; optional integer `save_slot` (0–999) uses normal command-line cold restore, subject to the engine's supported range; starts normal detection/engine execution once |
| `status`, `inspect` | Common state, CE state, current keymap actions and optional adapter state |
| `resource_messages` | AGI-only read-only preview of a logic resource's decoded messages; integer `logic`: 0–255 |
| `input` | Explicit down/up event; see below; success acknowledges enqueueing |
| `advance` | `frames`: 1–3000; waits for instrumented engine boundaries (MI4 main-loop frames; AGI completed logic cycles), maximum 120 s |
| `wait` | `field` dot path, `equals` JSON value, `timeout_ms` 1–120000 (default 10000) |
| `assert` | `field`, `equals`; exact JSON equality, with PASS/FAIL represented by `ok` |
| `session_create` | `title`; calls the existing CE service and flushes isolated configuration |
| `session_select` | `session`; selects an existing active, unarchived local session through CE |
| `saves` | MetaEngine enumeration: chooser IDs, filenames, descriptions and CE owners |
| `load` | MI4 `slot`: zero-based native slot in the active session bank; deferred production restore |
| `save` | Returns `native_save_menu_required`; use the game's actual Save menu via input |
| `storage` | Read-only effective storage paths after launch; all defaults remain under the owned test root |
| `storage_probe` | Creates fixed diagnostic files in owned cache/temp and a nested downloaded-data directory; rejects existing probe files, accepts no filename/path fields |
| `screenshot` | Requests the normal renderer screenshot; verify the actual output file separately |
| `quit` | Sends normal quit event and shuts down; closing stdin also quits |

One engine runs per process. Restart means quit and start a new process against
the same owned root. This deliberately exercises cold persistence instead of
trying to re-enter global backend/plugin initialization. There is no same-process
restart command. Waits do not freeze the engine; frames, rendering, audio timers,
scripts and normal event processing continue. A client must impose an outer
deadline as protection against an engine that stops yielding entirely.

### Input

`kind:"key"` accepts numeric ScummVM `key`, optional `ascii` and `flags` from
`common/keyboard.h`; `phase` is `down` or `up`. Native Grim controller pseudo-keys
are exposed through the logical adapter, not common keyboard numeric codes.

`kind:"action"`, `map`, `action`, `phase` uses the **installed enabled game
keymap's Action event**. `inspect.actions` enumerates available IDs. This is the
same production output event the keymapper emits, not a hardcoded game mutation.
Global backend actions are intentionally not exposed through this command.
Axis-valued Action templates require a hardware magnitude and return unsupported
here; use `kind:"axis"` with `map_physical:true` for those bindings. Mouse actions
use the event manager's current virtual pointer position.

Physical `kind:"button"` (`button` 0–31), `kind:"axis"` (`axis` 0–5,
`position` -32768–32767), and keyboard events may set `map_physical:true` to run
through the real keymapper before delivery. Otherwise the raw engine event is
queued. Mouse commands use `kind:"mouse_move"` or `"mouse_button"`, game-space
`x`, `y`, left/right `button` 1/2 and explicit phase. While a ScummVM dialog is
active, coordinates use its overlay surface instead. Bounds are checked against
the active surface. These commands never warp the OS cursor.
`mouse_move` also accepts signed `rel_x` and `rel_y` (-32768..32767) for
engines that consume relative mouse-look motion.

MI4 `kind:"logical"` supports `open_menu`, `confirm`, `cancel`, `skip`, `up`,
`down`, `left`, `right`. Windows uses the native PC keys; PS2 uses the engine's
native PlayStation key codes. `skip` uses Escape's normal movie/scene behavior.
Press and release in separate commands with an intervening `advance`. Do not
assume a down/up pair in a single polling batch is visible to game scripts.

### Save and state evidence

MI4 load calls existing `loadGame`, which defers the normal restore operation to
the engine loop. An immediate reply says `requested`, **not restored**.
Advance frames, check pending flags, enumerate
metadata/ownership, and compare restored scene/actor state. Native slots are
0–159 Windows and 0–3 PS2. Load verifies the active bank's ownership.
MI4's scripts supply required save metadata through the native Save menu. A bare
engine save request bypasses that setup and was experimentally found to produce
an incomplete disposable save. This path is now rejected before writing.
Native Save menu input is the supported save path; no metadata callback or save
payload is synthesized by the controller.

`saves` includes all chooser entries and their owners; chooser IDs are distinct
from native slot numbers. No test command deletes saves or modifies sidecars.
The existing CE routing, collision preservation and sidecar hooks remain owners
of all bank/persistence behavior. Direct API saves do not prove native menu use.

MI4 adapter fields include actual current set name, engine mode, selected actor
position, pending save/load flags, renderer and native slot count. Native menu
inspection compares the current Lua `system.buttonHandler` function against
known game menu handlers using raw reads, including table-valued handlers used
by LuaBase's production callback dispatch. `unsupported` means no known handler
matched, not that no menu exists. Cutscene level, handler kind and enabled/held
controls are separate source values. Normal mode and a selected actor alone
do not establish gameplay: the credits also have both. Bounded raw diagnostics
for fixed menu tables expose scalar fields, choices and actual text-object IDs.
The active native dialog also exposes bounded raw choices/current selection.
No semantic fields are inferred from screenshots or elapsed time.

Common CE inspection uses the existing service for session records/status,
pending queue entries and owners, native unlocked IDs, popup-seen keys, progress,
current sidecar, challenge mode, enabled cheats and permanent assistance flags.
Seen-popup keys and achievement credit are separate fields. Unsupported adapters
return an explicit `unsupported` result.

## Rendering and ownership decisions

The existing Event Recorder is useful for recorded input/playback, but does not
provide a semantic request/reply protocol or CE session/save inspection. The null
unit-test backend does not render MI4's 3D world. MI4 already has TinyGL; the
default mode selects it with SDL's dummy video driver and software presentation.
That path has no native desktop window. A second explicit
`--test-render=offscreen` mode selects classic OpenGL and creates the SDL window
hidden from its first creation. It is an offscreen graphics environment, **not**
an assertion that OpenGL works without a Windows desktop/driver/session.
The PS2 shader workaround remains classic OpenGL in this second mode.

The SDL window layer prevents test-mode cursor warping, grabbing, relative
mouse mode, display layout changes, maximizing and visible creation. SDL physical
input events are drained without delivery, so user keyboard/controller activity
cannot influence a test. OS message boxes and the engine fatal debugger are
replaced by structured test errors. Normal execution retains all these paths.
External browser/log-viewer and native file-dialog features are disabled in test
mode, and Windows process error boxes are suppressed without changing system
settings.

There is no worker thread touching game objects. The Windows entry point installs
a nonblocking inherited-pipe transport only after explicit activation. Commands
are drained by DefaultEventManager on the engine thread; the MI4 adapter adds an
actual main-loop frame boundary. Native menus still run their original Lua
handlers. Save serialization remains in the original deferred frame path.
Backend work uses OSystem; MetaEngine owns save enumeration; CE owns persistence.

## Python and PowerShell

From Python, use the bounded client in `devtools/ce/test_cli_client.py`:
run from that directory or add it to `PYTHONPATH`.

```python
from test_cli_client import Client
c = Client(exe, disposable_root, trusted_engine_data)
c.launch(windows_game_directory, 'windows')
c.command('advance', frames=2)
c.press('skip')
state = c.command('inspect')
c.close()
```

From PowerShell, run the Python regression driver with absolute paths:

```powershell
& $python devtools/ce/test_native_cli.py --exe $exe --extra $engineData `
    --artifacts $newDisposableDirectory --windows $windowsGame --ps2 $ps2Game
```

`System.Diagnostics.ProcessStartInfo` with `UseShellExecute=false`,
`CreateNoWindow=true`, `RedirectStandardInput=true` and
`RedirectStandardOutput=true` can also exchange JSON lines directly. Redirect
stderr to a separate log. Read each response before issuing a dependent command.
Every runner transcript records process identity, executable SHA256, requests,
responses and exit status. No sleeps serve as gameplay condition assertions.

Build with the canonical workspace `run-build-release-cleanenv.ps1` wrapper (location in private workspace AGENTS.md).
It uses an isolated environment and incremental compilation by default;
`-Clean` is a full rebuild for a technical reason or release validation.
Run it with `-UnitTests` for existing CxxTest/native checks. The native CLI is
compiled into the same normal Release executable by engines/module.mk and the
existing Windows build/project generator; there is no separate production binary.

## Adding an adapter

AGI exposes a read-only timing adapter, documented in [AGI.md](AGI.md).
Its CoCo3 pilot covers music waits and event-driven movement; it does not
establish AGI save/load or full-game compatibility.

Override `Engine::testCLIState()` and, only where required,
`Engine::testCLICommand(JSONValue&)`. Defaults explicitly report unsupported.
Read state only on the engine thread and publish source-defined semantics.
Use installed keymap actions and normal save APIs. Add a safe frame boundary
through `CETestCLI::frame()` if actual frame advancement is exposed. Do not expose
script execution, memory writes, arbitrary filenames or synthetic achievement
awards. Add a legitimate-data runtime scenario and cold-process persistence
evidence before documenting an engine capability as verified.
