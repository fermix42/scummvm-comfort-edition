# MacVenture regression harness maintenance

December 13, 2026. This maintenance changes tests only, preserving accepted
Macintosh and Amiga production implementations.

The dispatch recording engine now compiles the production `isSessionEnding()`
predicate, with controlled game state and host quit requests. Its existing
traversal, stack, immediate capture, retained-family and command-dispatch cases
remain. Additional cases exercise ending and non-ending sessions before
dispatch, after yielding loads/resumes and after completion with another frame
queued. Amiga retires ending frames; Macintosh retains its existing dispatch
path. Both ending causes are covered independently.

The input-wait probe also compiles that predicate instead of approximating only
the game-state half. Its matrix checks playing, losing and quitting states,
with and without host quit requests, and the Macintosh guard.

The remaining recording-harness audit found two other broken dependencies:

- The world-contract probe needed the current parent-validation helper and
  focus-window queue identifier. It now compiles the production helper and queue
  enum. Added cases cover valid/cyclic/self/out-of-range parents, rejected-write
  side effects and platform-specific focus-window snapshots.
- The sampled-sound probe used a removed adjacent decoder name as its extraction
  delimiter. It now extracts `decode12()` by its own function boundary, retaining
  all eight synthetic sample contracts.

Validation covers all sixteen committed compiled MacVenture component probes
and the Python container-export regression. All seventeen native gameplay
runners were inspected for CLI compatibility and their help/import paths were
checked with their existing dependencies. Command names were compared with the
current native CLI and MacVenture adapter. No additional interface drift was
confirmed. These parser/source checks are not fresh native gameplay runs.

Component tests execute production functions against recording boundaries and
synthetic inputs. They do not establish original-interpreter equivalence,
physical presentation/timing or complete-game qualification. No Macintosh
gameplay replay, engine workaround, release or deployment is part of this work.
