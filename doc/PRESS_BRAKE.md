# Press brake studies in Part CAM

A study accepts an open Sheet Profile with rectangular walls, constant
thickness and width, and cylindrical bends. It also accepts square boxes and rectangular
Sheet from Body boxes under the constraints below. The simulation checks a specific geometric
setup. A successful search does not certify production
feasibility. It does not evaluate load, material limits, springback, clamping,
handling or machine safety.

## Workflow

1. Open a Part with a calculated Sheet Profile or box. Activate CAM and
   select Create press brake study below Create CAM, or right-click CAM
   in the Part tree and choose the same command. A punch above a V die
   identifies the study in the toolbar, the menu and the tree. See the
   box requirements below for Sheet from Body.
2. Select the profile Body and, optionally, a stationary press frame. Each
   tooling station has a punch, a V die, the distance between shoulder
   centres, both working radii and an open ram lift. Add other stations to
   make them available to the search.
3. Lock any required bend, station and feed orientation at its manufacturing
   step. Changing the bend swaps the two affected steps. Unlocked steps can
   be reassigned. Calculate searches for the first verified sequence. A
   [progress bubble](OPERATION_ACTIVITY.md) shows elapsed time and the
   current phase. Stop abandons the current calculation without applying
   its result. Changing a parameter invalidates the plan.
4. Use the timeline, playback buttons or step buttons to inspect the result.
   On Prototype 1000 the backgauge moves into position first. The sheet
   enters from the front and returns to the operator after forming.
   The active bend is green. The speed selector ranges from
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
The ram moves the punch in Y. On Prototype 1000 the operator stands on
the negative X side. The sheet moves towards positive X to load, with no
axial translation. Tooling-only studies retain their axial path from the
negative Z side and can still use an alternative exit when available.
New stations use a 78-degree straight punch with a 12 mm shank and a
78-degree V die 90 mm high. The original 80-degree full wedge and die
remain available and existing station references retain their meaning.
The [Precitools LVD product range](https://www.press-brake-tools.com/cz/nastroje-ohranovaci-lisy-lvd.htm)
lists 78-degree straight punches and dies with this height. The shank
width and simplified sections are development assumptions. These profiles
have no manufacturer certification or holder geometry. The minimum
clearance applies outside the working contacts.

The one-piece 78-degree gooseneck punch uses the same nose and 12 mm
web. Above the tangent flanks the web shifts 18 mm towards negative X
over 24 mm of height, then returns to the centreline. The relief faces
positive X. Reversing feed changes which side of the sheet faces the
relief. The collision check and player use this same non-convex section.

Two deep gooseneck punches have a fixed 3 mm nose radius. Their nominal
dimensions come from the [Gunnarpress 19.225 drawing](https://www.gunnarpress.com/product/wila-system-80-gooseneck-punch-r3-0-h163/)
(80°, H163, 21 mm throat offset) and the [Gunnarpress 14.168 drawing](https://www.gunnarpress.com/product/bystronic-system-85-gooseneck-punch-r3-0-h250-14-168/)
(85°, H250, 22 mm throat offset). The head and undimensioned transitions
are prototype approximations. The nose is tangent to the two working
flanks. Each station retains its tool choice in the existing source field.
The original 78° gooseneck remains a separate choice.

Choose a separate calculated solid Body in the same Part for a custom punch,
die or stationary frame. References retain Body IDs. At calculation time
the study reads a private exact shape from the current calculated result.
No mesh or external tool file is needed to reopen the study. A custom tool
must contain the corresponding nominal contact region across the working
width. Only its intersection with the nominal profile can inherit the
analytical contact rule. All protrusions and the frame are checked as 3D
obstacles. Reliefs and end details may vary along Z. A missing contact region
or an inconclusive Boolean operation leaves the study unverified.

## Prototype 1000

Select Prototype 1000 under Machine to use a centred 1000 mm die and two
mechanical stops on one moving beam. The press is a dimensional preset. It includes
no real machine frame, tool holder or force limit. Existing tooling-only
studies retain their original die length. In the XY cross section the
unshifted punch extends towards positive Y. The die extends towards negative
Y, with the origin between the shoulders above the groove floor.

For the slim punch, choose Punch segments to append pieces in increasing Z
order, remove the last piece, return to a single piece, or select Automatic.
One alternative is a fixed 508 mm punch. The segmented set uses separate
25 mm pieces, one each of 30, 35, 40, 45, 50 and 100 mm, and two handed
100 mm end pieces. The prototype end recess is 20 mm deep along Z and
extends from Y = 12 to 48 mm. These are sample recesses. The lengths follow
the linked catalogue. Each station is an alternative setup.

Automatic enumerates ordinary pieces without replacement. It prefers
the greatest covered length within the bend and then the fewest pieces.
A proposed gap is shown in brackets and requires explicit selection.
Suggestions with gaps of 25 mm or more are omitted. The user can set
one gap at the joint nearest the centre. This is a geometric arrangement,
not a recommendation for acceptable spacing. Before calculation the outer
span must equal the bend length. Tool solids stay separate. A 116 mm
example uses 50 + [1] + 40 + 25 mm. Compatibility uses the existing
station, segment, position and machine fields of the study.

The player and the clearance check share one sequence. The fractions below
describe the animation within each bend. They do not specify machine speeds.

| Step | Fraction | Movement |
| --- | --- | --- |
| Position | 0–12% | The beam advances from its parked position. The sheet waits in front and the ram stays up. |
| Load | 12–32% | The operator pushes the sheet along +X to the stationary fingers. |
| Approach | 32–46% | The ram descends. The sheet and gauge stay in place. |
| Form | 46–64% | The gauge holds its X position. The sheet can move away as the bend forms. |
| Return | 64–84% | The gauge retreats with the rising ram and reaches park halfway through the return. A lip may need the coordinated release below. |
| Unload | 84–100% | The sheet clears the die and leaves towards the operator along −X. A verified alternative can include a tilt. |

The example uses two 16 × 6 × 76 mm flat bars
on a 1000 × 20 × 24 mm beam (Z × Y × X). These are simulation dimensions
chosen for the prototype. Each bar needs 4 mm of edge margin. The solver
uses the largest symmetric pitch that fits the current support width and
the beam, within a 20 to 900 mm pitch range. A 116 mm bend puts the centres
at Z = ±46 mm. Below 44 mm the prototype cannot place both bars. Other
machine presets can supply different dimensions and travel limits with
`BackgaugeSpec`. A user-editable gauge catalogue is still future work.

For the supported blanks, both tracks intersect the same longitudinal
section. Its maximum X is taken over both skins, wall endpoints and internal
vertical tangents on circular bends, including previously formed bends and
the chosen feed orientation. A square cut can contact at mid-thickness.
The gauge retracts beyond a conservative material reach with a 35 mm
margin plus any transverse wall allowance. The prototype rejects positions
beyond X = 600 mm. The check covers the finger and beam sweep against
the tools, including the moving ram during return. The same blocks drive
the display. Hiding them keeps their clearance checks active.
Actual drives, clamps, setup changes and machine frames remain outside
the prototype model.

Select a row and enable One bend to stop after that operation. Copy sequence
puts a tab-separated setup report on the clipboard, including X from the die
axis, contact Y from the die crown and the two Z positions on the prototype.
Only calculated plans can be copied. If the solver selects a tilted exit, the report
also lists the lift, tilt angle and forward travel for that step.

## Planned use of several presses and controller output

The current study covers the full sequence on one machine. A tooling
station change stays on that machine. The clipboard report and the
single-bend player do not transfer a workpiece between studies.

A future route should assign contiguous ranges of manufacturing steps
to separate studies. For a route ordered 4, 3, 2, 1, press A could own
steps 1–2 (bends 4 and 3) and press B steps 3–4 (bends 2 and 1). Each
study needs its own press, tools, stops and feed orientation. Preserve
stable source and bend identities across changes to the displayed order.

- Start each range from the verified output of its predecessor. Carry the
  actual formed geometry and its reference frame, including all prior bends.
  Allow a new loading orientation and check withdrawal and re-entry for
  the two setups separately. Flag unverified handling between machines.
- Reject missing, duplicated or overlapping steps in a complete route.
  A partial study can report only its own scope. Changing the source,
  sequence, tools or incoming state invalidates affected downstream results.
- Derive the future operator PDF and controller-specific programs from the
  same verified steps. Include machine identity, controller and postprocessor
  versions, units, datum, tool layout, gauge contacts and axis settings.
  Require a matching validated postprocessor and machine-specific checks
  before producing a program. Keep machine transfer and execution separate.
  The current geometric model exports no executable machine instructions.
- Test a two-press split against the same uninterrupted reference sequence.
  Compare the handoff shape and final shape, recheck second-stage collisions
  with formed walls, and cover source edits, save/reopen and Undo/Redo.
  Agree any required native document changes before implementing persistence.

## Four-wall box

Create one square Flat and attach one centred 90-degree Bend to each
side. Each Bend carries a rectangular Flat of the same width. All bends
must turn towards the same side, have equal working spans and leave a
positive end setback greater than the required clearance. The bottom
profile and bend attachments determine the axes. All nine regions keep
their native IDs. Additional cuts, hems, modified corners, uncentred bends,
arbitrary 3D tools and press frames are excluded for boxes.

A replacement Sheet from Body conversion may also supply the complete
box. The four 90-degree bends must cover the edges of a rectangular
bottom. Each wall extends beyond both ends of its bend by the common
inside radius R. The adapter verifies the nine native child bindings,
resolved frames, symmetric corner settings and full wall rectangles.
Detached children, rips and edits other than the returns below are excluded. The selection
and calculation use the conversion's child IDs, independent of row order.

Each bottom bend uses a centred punch 2 mm shorter than its bottom edge, with
1 mm relief on each end. A new converted study starts on Prototype 1000
with a station for each distinct span, a nominal V opening of at least
16 mm or eight thicknesses, a nose radius R and a lift of at least
35 mm or 1.6 times the greatest outside wall height. These are geometric
starting values. The user can adjust the tool parameters and lift.

At fraction u from bottom to wall the bend widens by R sin(πu/2) on
each end, including in the blank. The opposite band runs in reverse.
The inner radial displacement during folding stays at least this large,
so neighbouring walls remain in their own half-spaces up to the designed
zero-gap seam. The specified clearance excludes that seam. Playback uses
the same width law as the solid sections. A transverse bend projection
that can only establish contact within its widened margin gives an
inconclusive result.

For each candidate the active and opposite sides define the forming
section. The remaining sides travel with the base. For bottom bends, the punch end clearances keep
them outside the working span throughout the stroke. On Prototype 1000
the end walls stay outside the punch ends during front transfer. Both
finger tracks must lie within the support span and the transverse wing
height must leave clearance to the beam.

During tooling-only transfer along negative Z, the far side must cross the punch. Its
projection along the stroke of the sheet is a complete rectangle for each
flat or quarter cylinder. Test each projected region against the lifted
punch and recover the actual axial position of any witness. The V shoulders
support sliding along the base. Inter-operation handling outside the tools
is assumed clear and is omitted from the timeline.

### Inward returns on converted boxes

Add a centred 90-degree Bend on the top outside edge of one wall or
two opposite walls. Attach a rectangular Flat of matching span to each
new Bend. The reach from the inner wall face is the inside bend radius
plus the straight Flat length. A 10 mm return at R3 therefore needs a
7 mm Flat. This construction keeps separate native IDs for the bend and
the straight part. The adapter verifies the edge owner, position, normal,
turn, thickness and rectangle against the converted wall. The return
punch matches the return span. New return stations start with 16 mm
shoulder spacing, subject to the same continuous support check.

A Sheet Profile on a converted wall can also supply the return. Select
the top outside edge of that wall and use a single bend followed by a
straight flange. The adapter checks both children against their authored
route, including the attachment, direction and width. Only the children
supply material. The group itself does not add another bend. A supported
single Body is selected automatically when opening the study.

The search forms the returns first, the plain transverse walls next,
then the pair of walls on the return axis. Each pair can be reversed.
The transverse returns move with the base. The check includes their
full thickness and rising edges. An unsuccessful search within this
order gives an inconclusive result.
If a straight exit hits the punch after a verified stroke, the
solver can try a rigid forward exit for a converted box with two upright
plain transverse walls. It checks the built-in slim or gooseneck punch
in one piece, in the normal feed orientation. The sheet rises off the
die, rotates clockwise about the active bend centre in XY, then slides
toward the operator along negative X. The search tries 1 to 35 degrees
in one-degree increments. Conservative bounds cover the whole lift,
turn and translation against the tool envelopes and parked gauge.
The player and step report use the same verified movement. Free space
outside the tooling is assumed. The calculation does not model elastic
opening of side walls, adjacent returns or closed hems.

With one inward return on the active wall, a deep punch can catch the lip
while rising. For a normal feed with both transverse walls upright, the
search can then try a coordinated retraction. The ram rises continuously.
During the second quarter of its return the sheet lifts clear of the die.
In the third quarter the sheet moves towards positive X to release the lip.
After the ram opens the sheet leaves towards negative X. Clearance is
checked on every interval, including the changes of direction. The player
and report use the calculated travel. Opening a saved study recomputes
the path on Calculate.

### Box checks

Run `zima_cpp_press_brake_box_tests` to build a 120 mm square base, 1 mm
gauge, 2 mm inside radii, 116 mm centered tools and four 22 mm straight
walls. The outside height is 25 mm. With 16 mm shoulder spacing, a 2 mm
punch nose and 0.05 mm clearance, 35 mm lift admits all four bends.
In the tooling-only setup at 27 mm lift the final axial withdrawal hits
the punch between clear endpoints. At 18 mm the last axial insertion
already fails. On Prototype 1000 both 35 and 27 mm lift admit front
transfer because the end wall no longer crosses the punch. The test checks the actual
3D overlap in the rejected pose, the two endpoints, generated material
volumes and cold regeneration. Pass a new output file path as its only
argument to retain both tooling-only studies. Append `prototype` as a
second argument for the long die, mechanical gauge and 50 + [1] + 40 + 25 mm
punch configuration. Set `ZIMA_VERIFY_BRAKE_BOX` to this Part for the
additional GUI contract. With the prototype fixture, set
`ZIMA_VERIFY_BRAKE_CAPTURE=1` for screenshots and the tab-separated
report. Add `ZIMA_VERIFY_BRAKE_FRAMES=1` for the continuous playback
sequence and `ZIMA_VERIFY_BRAKE_DETAIL=1` for close views of the first
and last bends.

For a 300 × 200 × 50 mm converted fixture with 3 mm sheet, R3 and the
first bend along a long side, run the box test with
`input.prtz returns returns.prtz`. It reduces the extrusion to 44 mm
and adds two 90-degree bends and two 7 mm flats to preserve the outside
height. Use `returns.prtz simulate-returns straight straight.prtz`
then `straight.prtz simulate-returns goose both.prtz` to save both
studies in a new copy. The gooseneck is used on the last pair of bends.
The fixture checks the 174 mm opening and absence of interference at
80 mm lift. On the final stroke of the prototype the sheet can enter
at 25 mm lift but collides during front removal. At 48 mm a straight
front exit still hits the punch between clear endpoints. The
test verifies each witness by intersecting the actual solids. At 48 mm
the last two strokes admit a 12.343 mm lift and 7 degree roll with a
72.965 mm forward pull for the gooseneck punch. The test independently
checks the moving solids in intermediate poses. Run
`returns.prtz simulate-returns goose Box-10-48.prtz tilt` to keep that
study in a new Part. The sample has its own
document ID so the source can remain open alongside it.

Set `ZIMA_VERIFY_BRAKE_RETURNS` to the new return fixture or the copy
containing both studies for the additional GUI contract. It checks the
tool selector, report, camera across all six strokes, tilted exit at
48 mm, blocked withdrawal at 25 mm and cancellation without changing the
saved study. Set `ZIMA_VERIFY_BRAKE_TILT=1` to capture the final exit.

For the additional five-bend check, pass a copy of the 300 × 200 × 50 mm
converted box with a 40 mm straight return on its third Flat as
`input.prtz profile-return`. Set `ZIMA_VERIFY_BRAKE_PROFILE_RETURN` to
the same input for the GUI test. The 3 mm fixture uses punch spans of
286, 186 and 194 mm. With 89.6 mm ram lift and 0.05 mm clearance both
deep punches allowed a 10.36 mm sheet lift and 12.05 mm rearward shift.
The native check compares the actual solids in intermediate poses and
rejects a modified exit. The GUI test checks three stations, playback,
Cancel, save and reopen, Undo/Redo and unchanged confirmation.

## Calculation

- The workspace adapter follows the authored Sheet Profile route and its
  child Flat and Bend identities. It rejects unsupported downstream features,
  varying widths, corrected end sections, unrecognized bends and incomplete
  history. The separate box adapter accepts only the four branches above.
  Hems, cutouts and arbitrary converted STEP parts remain outside these models.
- Each moving band keeps its developed neutral length. For nonzero turn the
  neutral radius equals that length divided by the absolute turn in radians.
  The mid-surface follows at the material offset of the final bend. At zero
  turn the chord formula has its straight limit. Each rigid wall is tangent
  to the current bend. A symmetric V setup uses the instantaneous contacts
  with the circular shoulders to solve ram position and support length.
- With a fixed backgauge, the rear skin can otherwise cross the stop plane
  early in forming. The model transfers the minimum excess reach divided
  by the cosine of the half angle from the rear straight run to the front
  run. The total straight length, neutral bend allowance and tangencies
  are preserved. The transfer must vanish at full bend. The support and
  velocity bounds include this transient sliding. A blank projecting
  below the die top at entry cannot use this straight loading path.
- A backward search removes one bend at a time. Its cache is local to the
  input and includes the state, bend, tooling, direction and verification
  pass. Every candidate must also pass an independent forward traversal.
  The native search additionally supports a bounded cost search over tool
  changes and reversals. The interactive command uses first-success search.
  For built-in prototype tools the independent forward checks run in
  batches of at most four. The search consumes results in bend order and
  owns the cache and collision witness. Custom solids use serial checks.
- The stroke check uses solid bounds, OCCT distances and recursive time
  subdivision against conservative displacement bounds. An inconclusive
  interval cannot count as clear. Front transfer separates loading, lifting,
  shifting and pulling at velocity changes. The distances come from the
  current tool and blank extents. Axial transfer uses the swept prisms of
  the sheet bands. For a uniform prismatic tool the fully engaged position
  covers every axial overlap. No freely moving grippers, arbitrary gauge paths or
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

### Windows development checks, 2026-12-30

On a private copy of the five-bend fixture described above, the Windows
GUI measured the time from Calculate to the available plan. The serial
forward pass took 19.41 s with H163 and 19.71 s with H250. With up to
four concurrent checks the corresponding times were 12.95 s and 12.99 s.
These are individual measurements on the development machine. Both
configurations retained the same bend order and lip release. The straight
and 78° gooseneck trials showed an obstruction. The GUI test compares
sheet, ram and gauge mesh positions across the first cycle, checks the
fourth stroke during release and verifies Stop and Cancel. Under concurrent
test and build load the final GUI run took 16.97 s and 18.17 s respectively.

For each punch the five-bend fixture also sampled the two finger solids
and the beam at 28 positions per bend. Both fingers touched the blank
after each insertion within 0.000001 mm. The independent Boolean checks
found no overlap above 0.000001 mm³ at any of the 140 positions per punch.
These samples supplement the interval checks used by the planner.

The two-return check also exercised the 25 mm obstruction and 48 mm
tilted exit with both the straight and offset punches. The four-wall
prototype check covered the segmented punch at 27 and 35 mm lift.
These tests use simulated geometry. Linux execution and measurements
on an actual press remain open.

### Windows development verification, 2026122905

- The native tests exercised L, U, Z and four-bend hat sections, a required
  tooling change, an impossible setup, a locked step, rejection during
  withdrawal, a mid-stroke obstruction confined to one end, a relieved punch
  and a missing punch tip. Both the active profile and a rolled-back profile
  were checked with a later tool Body present.
- The mechanical gauge test covers bar pitch, narrow supports, a second
  set of machine dimensions, travel limits, an intermediate beam obstruction,
  an inclined lip and contact inside a circular bend. The box test checks
  both feed orientations and the verified and rejected withdrawal cases.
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
  arbitrary segmented profiles, independently driven fingers and a shared
  machine catalogue remain unverified or outside the current implementation.
