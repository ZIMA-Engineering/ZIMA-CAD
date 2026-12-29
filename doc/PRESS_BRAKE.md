# Press brake studies in Part CAM

The first implementation addresses one open sheet profile with rectangular
walls, constant thickness and width, and cylindrical bends. It is a geometric
study of a specified setup. A successful search does not certify production
feasibility. It does not evaluate load, material limits, springback, clamping,
handling or machine safety.

## Workflow

1. Open a Part with a calculated Sheet Profile. Activate CAM in the Tree and
   select Press brake, or create a study from the CAM context menu.
2. Select the profile Body and, optionally, a stationary press frame. Each
   tooling station has a punch, a V die, the distance between shoulder
   centres, both working radii and an open ram lift. Add other stations to
   make them available to the search.
3. Lock any required bend, station and feed orientation at its manufacturing
   step. Changing the bend swaps the two affected steps. Unlocked steps can
   be reassigned. Calculate searches for the first verified sequence.
4. Use the timeline, playback buttons or step buttons to inspect the result.
   Each operation shows axial insertion, approach, forming, retraction and
   axial removal. The active bend is green. The speed selector ranges from
   0.25× to 4×. Times are illustrative. The punch, die and fixed frame can
   be hidden separately to inspect the sheet. Visibility does not change
   clearance checks. Outside the tool envelope the workpiece is repositioned
   for the next operation in assumed free space.
5. OK stores the setup and order under CAM. Cancel discards the draft.
   Each study is independent. Opening a saved study always requires a fresh
   check before playback. A sequence alone is never clearance evidence.

When a rejected trial has a collision witness, the player shows the two
affected regions in red and marks the measured location. The label identifies
the trial, tool, stroke phase, angle and pair. This example may come from any
rejected branch of the search. It does not establish the earliest contact.
No playback is offered if the search cannot verify a complete sequence.

## Coordinates and tools

The origin is on the centre plane of the tool. Y is up, X is transverse to
the bend, and Z follows the bend. The open die shoulders and the unshifted
punch tip are at Y = 0. Centre the workpiece and working width at Z = 0.
The ram moves the punch in Y. Loading and unloading use the negative Z side.
The built-in tools have 80-degree included angles. The minimum clearance
applies outside the working contacts.

Choose a separate calculated solid Body in the same Part for a custom punch,
die or stationary frame. References retain Body IDs. At calculation time
the study reads a private exact shape from the current calculated result.
No mesh or external tool file is needed to reopen the study. A custom tool
must contain the corresponding nominal contact region across the working
width. Only its intersection with the nominal profile can inherit the
analytical contact rule. All protrusions and the frame are checked as 3D
obstacles. Reliefs and end details may vary along Z. A missing contact region
or an inconclusive Boolean operation leaves the study unverified.

## Calculation

- The workspace adapter follows the authored Sheet Profile route and its
  child Flat and Bend identities. It rejects unsupported downstream features,
  varying widths, corrected end sections, unrecognized bends and incomplete
  history. Separate branches, hems, cutouts, converted STEP parts and box
  corners are outside this first profile model.
- Each moving band keeps its developed neutral length. For nonzero turn the
  neutral radius equals that length divided by the absolute turn in radians.
  The mid-surface follows at the material offset of the final bend. At zero
  turn the chord formula has its straight limit. Each rigid wall is tangent
  to the current bend. A symmetric V setup uses the instantaneous contacts
  with the circular shoulders to solve ram position and support length.
- A backward search removes one bend at a time. Its cache is local to the
  input and includes the state, bend, tooling, direction and verification
  pass. Every candidate must also pass an independent forward traversal.
  The native search additionally supports a bounded cost search over tool
  changes and reversals. The interactive command uses first-success search.
- The stroke check uses solid bounds, OCCT distances and recursive time
  subdivision against conservative displacement bounds. An inconclusive
  interval cannot count as clear. Axial transfer uses the swept prisms of
  the sheet bands. For a uniform prismatic tool the fully engaged position
  covers every axial overlap. No freely moving grippers, back-gauge paths or
  obstacle-free transfers between different machines are inferred.
- Search runs on private input snapshots. Playback uses the computed pose
  and cached tool meshes in a dedicated view. It never writes geometry to
  the source Part. Verification stops on budget exhaustion or cancellation.

## Persistence and tests

The Part envelope is 76 and the payload version is 99. The additive
`brake_studies` field defaults to an empty list when reading earlier
supported Parts from version 9 onwards. Opening does not rewrite files.
Assemblies and Drawings keep their established formats. Historical pre-v9
documents are outside the conversion chain.

Run `zima_cpp_press_brake_tests` for the motion, search and storage
contracts and `zima_cpp_press_brake_ui_contract` for CAM creation,
playback, language switching, confirmation, reopening and Undo/Redo.
The conversion also requires the existing native document, template,
factory FORM and localization suites.

### Windows development verification, 2026122905

- The native tests exercised L, U, Z and four-bend hat sections, a required
  tooling change, an impossible setup, a locked step, rejection during
  withdrawal, a mid-stroke obstruction confined to one end, a relieved punch
  and a missing punch tip. Both the active profile and a rolled-back profile
  were checked with a later tool Body present.
- The GUI test creates a calculated U profile, edits it through the CAM tree,
  checks playback, speed changes, independent tool visibility, a rejected
  stroke, Cancel, unchanged OK, deletion, saving, reopening and Undo/Redo.
  It switches through all seven interface languages.
- For the additional interactive 3D fixture, set
  `ZIMA_VERIFY_BRAKE_DEMO` to an absolute path to a calculated L Part with two
  saved studies. Both use a punch and V die with end reliefs. The second
  adds a fixed Body named `Stop` intersecting the sheet during forming.
  In the tested file playback was available for the first study. The
  second displayed the rejected position at 45 degrees and retained the
  witness after hiding the frame. The run with both studies and
  `ZIMA_VERIFY_BRAKE_CAPTURE=1` passed 54 GUI checks. These optional local
  files are not factory library assets or dependencies of the default tests.
- The immutable version 9 Part, fastener and Assembly fixture hashes matched
  their release manifest. The documented legacy project check used copies
  only. Its pre-version-9 files were rejected by both runtimes, so this check
  establishes no conversion or downstream geometry result for those files.
- This is a Windows development check. Linux execution, shop-floor testing,
  segmented tool assembly, independent back-gauge travel and a shared
  machine catalogue remain unverified or outside the current implementation.
