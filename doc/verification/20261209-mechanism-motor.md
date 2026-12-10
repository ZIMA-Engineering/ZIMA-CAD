# Basic mechanism motor verification

## Behavior and lifecycle

An explicit existing Revolute or Prismatic drive can run at a signed constant
speed. Motor Properties reuses `MechanismDefinitionDialog`, its internal
SubWindow, private pending definition, source-generation guard and single OK
transaction. The dialog displays angular speed in the configured angle unit
per second and linear speed in the configured length unit per second. Native
storage remains radians/s and mm/s. Empty drive selection removes the motor;
manual motion remains available. There is one explicit motor per mechanism.

Start prepares motion if necessary, then samples monotonic elapsed time against
the accepted starting coordinate: `q(t) = q_start + speed * t`. Playback uses the
existing prepared planar/spatial solver and transient occurrence presentation.
It does not use rounded manual increments. Pause/resume starts a new time anchor
at the accepted pose. Direct and coupled bounds stop at their exact value;
unreachable states retain the last valid pose. Source invalidation, manual
manipulation, reset and controller retirement stop playback. Opening a document
or Properties does not start the motor.

The Tree exposes Motor selection, double-click and context Properties. Its View
symbol is anchored to the exact joint support with a 24 logical-pixel size and
a 28 logical-pixel horizontal offset to avoid the grounding mark. Existing
screen icons retain their zero-offset default. This is presentation only;
the native support and reference identity are unchanged.

The implementation reuses the already persisted `driven_joint_id` and
`drive_speed`; no native version, required file data or template changes are
introduced. The internal-converter requirement in AGENTS.md applies when the
following features extend the persisted contract. Windows 2026120904 predates
this motor implementation; its accepted development launcher is preserved.

## Completed Windows verification

The private native GUI runner passed 50 cases in 59.552 seconds:

| Fixture | Speed signs | Independent checks |
| --- | --- | --- |
| Planar four-bar | Both | Driven coordinate versus elapsed time; visible prepared motion |
| Spatial slider | Both | Signed mm/s, asymmetric lower/upper limits |
| Spatial revolute | Both | Radians/s conversion, exact limits at four complete turns |
| Rotation ratio | Both | Output `q2 = -2*q1`; output bounds constrain the motor |
| Left-handed screw | Both | Output `s = -6*q/(2*pi)`; output travel constrains the motor |

Each fixture runs in cs/en/de/fr/ru. Cases exercise the real toolbar and internal
Properties, Cancel, unchanged OK, zero-speed rejection, changed OK, Undo/Redo,
native save/reopen, 100 deterministic samples, resume, limits, reset, the actual
Qt playback timer and source invalidation. The camera, authored document,
revision, material-calculation count, source vertex allocation and GPU mesh
upload count remain unchanged during playback. A framebuffer comparison confirms
visible motion. Zoom retains the symbol dimensions. Screenshots of all five
localized Motor Properties and paused Views were captured; the Czech symbol
placement was inspected after correcting its initial overlap with grounding.

The positive planar case in every language additionally exercises actual Tree
single/double clicks and context Properties, removal Cancel, confirmed motor
removal, absent-drive rejection, native reopen and removal Undo/Redo.

The existing full Assembly/Mechanisms GUI matrix passed in 149.485 seconds.
It covers five languages, Light/Dark/Light, nested editing ownership, ordinary
selection, construction history, 15 manual four-bar/nested/slider cases,
unsupported manual drives, real dragging, reset, Escape, middle-button OK,
Cancel, source replacement, resizing and progressive joint authoring.
The candidate test initially raced the existing deferred physical-analysis
completion: only `needs_save` changed, with no revision or calculation change.
Fixture setup now finishes that analysis before measuring context-menu
invariance. The original strict document/counter comparison remains intact.
The accepted 0904 binary also passed the full matrix independently.

The localization audit passed 6,013 keys and 5,556 production translation calls,
with matching keys, nonempty translations and placeholder preservation in all
five languages. The native Windows build and diff whitespace check passed.

## Measured scope and limits

One hundred solver/presentation dispatches followed by a final presented frame
took 29.784–36.152 ms, median 32.932 ms, across the 50 small fixtures. This is not
100 separately rendered frames, a frame-rate benchmark, or evidence of large
robot performance. The separate real timer test confirms Start/Pause behavior.

The motor retains the existing solver's supported topology and reachability
limits. Cylindrical/Spherical multi-coordinate motors, multiple independent
motors and speed profiles are not implemented. Motor playback in an activated
nested occurrence was not separately exercised; the existing nested manual
matrix passed. Native Linux execution remains unverified.

Machine-readable evidence, binary identity, test-source hash, measured cases and
retained-log hashes: [motor record](20261209-mechanism-motor.json).
