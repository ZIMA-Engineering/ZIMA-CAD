# Manual motion, mechanism presentation and imported Origin normalization

## Scope and implementation

The December 8 repair adds STEP Tree context **Transform to origin**, preserves
the existing exact placement by baking it into the stored B-Rep/topology, then
resets placement relative to the owning Body. It uses the existing native fields;
no schema, template or external-source mutation is involved. Face/edge reference
identities and appearance are retained. Direct consumers of the reset imported
Origin are rejected with an explicit repair message, because that datum changes.

An existing, explicitly accepted invalid-STEP diagnostic no longer blocks a
placement-only Properties confirmation. Both the native command and GUI modeling
confirmation recognize the unchanged source warning. New errors and unresolved
placement remain failures. The warning and unavailable physical properties stay
attached to the invalid material; this is not geometry healing.

Manual mechanism preparation no longer requires `driven_joint_id`. The runtime
selects an initial movable joint without writing a drive into the document.
Spatial Tree selection changes the manually controlled joint. Native limits and
feasibility checks remain active. Motor authoring is a separate future command.

Mechanism presentation includes yellow grounding markers, inactive joint symbols,
part/entity reference-hover feedback, distinct definition icons and New mechanism
in the group context menu. The redundant management toolbar action is removed.
Creation and editing still share the existing internal dialog and native commands.

## Native verification

- `manual-planar-native-1208.log`: planar equations, repeated forward/reverse
  poses, limits, progressive undriven preparation and persistence passed.
- `manual-spatial-native-1208.log`: 648 updates / 216 articulated poses, 16
  support orders, 18 camera-ray gestures, coupled stops, exact Reset/Cancel,
  flexible followers, source loss, native roundtrip and Undo/Redo passed.
- `robot-manual-native-1208.log`: a private GP10 copy with four members and three
  joints passed 60 moves and 720 independent marker equations, phase, exact reset
  and save/reopen, without body calculation or nominal-placement mutation.
- `manual-confirmation-native-1208.log`: existing first/second failed-OK tests
  passed for creation/editing, changed draft/source, Cancel, save/reopen,
  regeneration and Undo/Redo. An unchanged retry reuses the failed calculation.
- `import-origin-robot-1208/part4c.log`: actual Part 4 with its hole passed exact
  topology comparisons at 1e-7, stable identities, unchanged Body frame and
  appearance, Undo/Redo, no-op, reopen and cold regeneration. 3,891 topology
  entries; normalization took 7,222.7 ms and one body calculation in that run.
- `import-origin-robot-1208/part5.log`: invalid Part 5 passed the same normalization
  lifecycle for 19,088 topology entries, retaining unavailable physical properties;
  13,205.7 ms and one calculation. These are fixture measurements, not general
  latency guarantees. Independent downstream Sketch-coordinate checks are not
  included in this matrix.

## GUI verification

All results and captures are under `build/verification/`.

- `manual-mechanism-gui-1208`: 137.863 s, five languages and Light/Dark/Light,
  actual context creation and guided commands, yellow anchors, inactive joint
  symbols, undriven preparation, Tree/View selection, Cancel, Undo/Redo and native
  reopen passed. `manual-mechanism-gui-final-1208b` passed in 140.061 s, including
  two independent definitions, correct Properties ownership, creation Undo/Redo
  and expanded-icon contrast. An earlier final attempt stopped at an existing
  passive-Section Tree visibility precondition; the unchanged test passed on its
  fresh rerun. No assertion was removed from that test.
- `manual-mechanism-translations-1208`: catalog coverage, placeholders and actual
  language switching passed in Czech, English, German, French and Russian.
- `invalid-import-move-gui-final-1208b`: actual Part 5 Properties moved 5 mm and
  closed on the first OK, then saved and passed Undo/Redo with the same diagnostics
  and valid placement. First OK took 12,112 ms; this is not a speed improvement.
  The final linked executable repeated the same lifecycle successfully in
  `invalid-import-move-gui-delivery-1208` (15,523 ms first OK).
- `component-origin-gui-final-1208`: first reference entry, two complete draft
  constraints, Origin reveal/hide, both entry orders, third row, Cancel, native
  save and Undo/Redo passed without an Origin-button placement change.
- `robot-properties-gui-final-1208`: repeated Origin toggles with two draft
  constraints on NAUO2/3/4/5, four successive angle edits per component, independent
  angle equations, stationary followers before OK and Cancel passed. No material
  calculation occurred. Numeric previews took approximately 1.6–2.0 seconds.
  The reported first-entry Origin jump was not reproduced in these cases; no
  unverified shared-placement solver change was made.
- `robot-manual-gui-final-1208`: all three joints, 12 actual camera-ray mouse
  gestures, native stop/reverse behavior, exact Escape/Reset, mode visibility,
  unchanged native data/revision, zero body calculation, unchanged CPU geometry
  buffer and GPU upload count passed. Preparation/readback: 159–175 ms in the
  preceding runs; final event-to-frame-readback p50 53.773 ms, maximum 56.5904 ms.
  This measures an event and synchronous framebuffer readback, not OS presentation.
  A 24-frame GIF encodes actual Qt window captures from the second joint's drag.
  The test distinguishes a free return from reversal after clipping at a stop:
  consumed overshoot intentionally does not accumulate a mouse dead zone.

## Robot data and limits

The user's initial GP10 snapshot had two disconnected authored joint groups: base/NAUO2
and NAUO3/NAUO4. Preparation still must reject a disconnected mechanism. The demo
initially used a separate four-member, three-joint copy prepared from existing
ordinary placement rows. The later explicitly requested transfer into the original
assembly is recorded below; all seven source Parts remain unchanged.
`robot-mechanism-live-1208/sources.json` records original file hashes.

Part 5's missing ordinary Assembly rotation handle is explained by its angle row
having no limits: the existing ordinary handle contract requires at least one
bound. The Mechanisms manual handle does not impose that ordinary-display rule.

Axis-creation and numeric-placement optimization remain deferred by the user.
Motor selection/drive authoring is future scope. This Windows verification does
not establish Linux execution, every disconnected configuration, arbitrary
mechanisms or exhaustive dependent-Sketch coverage.

## Delivery

The final Windows GUI and CLI were installed at 15:02 on December 8, 2026 after
all required checks passed. Executable hashes, matching runtime dependency
closure and previous executable backups are recorded by
`build/verification/promote-manual-motion-1208.py` in
`manual-motion-ready-1208/manifest.json`. The normal repository-root
`zima-cad.bat` remains unchanged and points to this local build. Qt is 6.11.0 and
OCCT is 8.0.1. All eight original robot source-file hashes remained unchanged.
The installed normal-runtime GUI then passed the actual context-action smoke
matrix in all five languages (`manual-motion-installed-smoke-1208`, 10.701 s),
including Undo/Redo and native persistence. Installed CLI build-info also passed.

GUI SHA-256: `223B0A30E0B4E1141755D58D166B8B3C2A3C6C074EB4D9DCBAF32B7AB23F16AA`.
CLI SHA-256: `BE679B40199C961DF88C9D158873AFC2E5BCB1359CC9E2BA9AA8F4CFA06B7D45`.

The demo is `build/verification/robot-manual-demo-1208/robot-mechanism-test.asmz`;
its accompanying Parts are in the same directory. The actual GUI animation is
`robot-manual-motion.gif` in that directory. Open the copy, select Mechanisms,
prepare movement, select a joint in the Tree and drag its purple control.

## Authorized transfer into the original GP10

The user subsequently requested copying the working example into the original
robot to learn its operation. The original assembly and all seven Part files were
backed up byte-for-byte in `build/verification/robot-transfer-1208-150835/` before
any replacement. `manifest.json` records their original hashes.

Only the mechanism definition in
`config/lib/04-MANUFACTURERS/81-ROBOTS/02-YASKAWA/GP10/GP10.asmz` was changed.
It retains the original mechanism ID, grounds NAUO1, and adopts three existing
axis/angle pairs for NAUO2, NAUO3 and NAUO4. NAUO5 follows NAUO4 through an
explicit fixed joint, retaining all its authored placement references. NAUO6
and NAUO7 remain outside this demonstration, with their original placement.
The definition has no motor. Czech mechanism and joint names are user-document
content, not new application strings; no translation keys were introduced.

`robot-transfer-native-1208.log` records 12 moves, independent checks of the
NAUO5-to-NAUO4 relative frame, exact Reset, Undo/Redo and native save/reopen.
Comparing the complete native serialization with the mechanism field restored
to its original value proved that no other assembly content changed. Movement
did not calculate material.

`robot-transfer-gui-1208` passed the full seven-Part assembly in 26.716 seconds:
three joints, 12 actual camera-ray mouse gestures, exact Escape/Reset, mode
visibility and unchanged native data/revision, CPU buffers and GPU upload count.
Preparation plus framebuffer readback took 285.404 ms; event-to-frame-readback
p50 was 54.073 ms and maximum 55.2706 ms. These are measurements of this fixture,
including synchronous readback, not general display-latency guarantees.
The 24-frame `robot-manual-motion.gif` in the backup/staging directory contains
actual GUI captures of the full robot's second-joint gesture.

After both checks passed and the original source hashes were rechecked, the
verified assembly replaced the original through a single-file atomic rename.
`installed.json` records the destination, backup and resulting SHA-256:
`ed3ca23e52e5dab19d36e171f04902541dc3c100b563b5790cc2be032b239a7c`.
The seven source Part hashes remained unchanged. This transfer did not require
a further product behavior change or replacement of the already verified normal
Windows development executable.
The installed normal CLI subsequently opened the original path and returned all
seven occurrences with an unchanged, clean document (`revision: 0`, no pending
save). `robot-transfer-installed-reopen-1208.jsonl` records both successful
read-only commands; the original assembly hash remained equal to the installed
hash afterwards.
