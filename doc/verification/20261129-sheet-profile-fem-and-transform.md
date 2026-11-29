# Sheet Profile editing, shaft FEM and sheet conversion

## Scope and authorization

The user authorized native definition extensions, completion of the sheet-metal
and FEM work, commit/push, and a Windows GitHub release. Generated Profile
children retain parent-owned geometry and expose Edit; independent Bend/Flat
Properties become available after Explode. Ordinary selection proceeds from
the complete Profile to its details through the existing candidate cycle.

## Implementation

- A Profile child may own a two-sided Length/Up-to extent. An absent override
  inherits the parent extent. Preparation regenerates the parent's derived
  children while retaining their identities and each child's authored override.
  Hidden generic Sketch/placement controls cannot rewrite the generated child.
- Profile inspection displays the driving route and parameter dimensions.
  Child end corrections continue to use the existing native Sketch editing
  contracts. Selection/inspection do not create transactions.
- Explicit Profile calculation retains the input boundary required by its child
  extent editors. Input completeness checks use the current material boundary
  consumed by attachments, rather than requiring historical original edges.
  A retained first Flat may correctly have no historical original-edge packet.
  The actual Flat and Bend child dialogs both open and accept unchanged values
  with zero body calculations and an unchanged document revision.
- The shared candidate cycle maps a generated child's hit Sketch to its owning
  Flat/Bend and offers the complete Profile first. LMB after RMB at the same
  pointer position confirms the cached offered candidate instead of resetting
  the cycle when an ancillary candidate disappears. Pointer movement, scene
  invalidation and a new click after confirmation keep their existing behavior.
- Sheet from Body hides consumed RIP definitions after successful conversion;
  the ordinary Show action can expose them again.
- Transform to exchanges an independent Bend and Sheet Revolution in one
  transaction. It preserves the angle, feature and Sketch identities, remaps
  authored cap/skin/boundary roles, and revalidates dependent placement. Returning
  to Bend sets the inner radius to the resolved sheet thickness. A changed
  revolution axis can reposition the following chain. Bound generated children
  require Explode/Detach before independent type conversion.
- A cylindrical FEM region is the exact intersection of selected coaxial native
  cylinder faces with an axial interval. The source face owns radius and axis;
  the placed condition supplies the axial station, offset, length and reversal.
  Existing angular trims and holes remain part of the native region.
- Radial support constrains radial displacement at each node; the axial option
  is independent. Ordinary XYZ translation constraints remain selectable.
- Moment accepts signed Mx/My/Mz combinations in the global or placed frame,
  or a scalar moment about the selected cylinder axis. Consistent surface loads
  are constructed from the full polar area-inertia matrix and checked for zero
  resultant force and the requested resultant moment. Free rigid modes remain
  solver errors rather than being silently restrained.
- The Sketcher command toolbar computes one width before restoring painting.
  Removing the deferred width correction prevents a transient narrow toolbar
  during tool changes. This does not alter Sketch equations or constraints.

## Local Windows evidence

Environment: MSVC Release, Qt 6.11.0, OCCT 8.0.1, Gmsh 4.15.2. Tests use isolated
documents/settings. The user's running development instance is not stopped.
The implementation remains shared with Linux; Linux execution is unverified.

| Check | Result |
| --- | --- |
| Native Profile child extents | Passed 25 child/mode cases, slanted targets, both material sides, full-thickness/correction equations, atomic rejection and native reopening; complete native Profile suite 14.49 s on final code |
| Native Profile end editing | Passed master/intermediate Flats, both endpoints, X/distance dimensions, locks, repeated drags, native/external contacts and reopening |
| Integrated Profile GUI | Passed creation/editing, parent-first hover, child cycle/confirmation and Tree synchronization, driver Sketch and dimensions, zero-calculation unchanged child OK, dependent source edits, Explode, save/reopen and Undo/Redo; 15.393 s |
| Shaft FEM native | Passed T4/T10, radial/axial support, cylindrical clipping, torque component combinations, frame transforms, reversal, force/moment balance and persistence; 1.76 s on final code |
| Shaft FEM GUI | Passed actual condition creation/editing, global Mx/My/Mz combinations, native save/reopen and Undo/Redo; 9.080 s |
| Existing FEM GUI | Passed pressure, thermal and existing FEM workflows; 88.949 s |
| RIP visibility GUI | Passed automatic hiding, explicit Show and Undo/Redo; 15.942 s |
| Sheet conversion native | Passed repeated conversions in a Bend–Flat–Bend chain, edited axis and angle, stable IDs, dependent frames, cold calculation and Undo/Redo; 2.09 s on final code |
| Sheet conversion GUI | Passed real context-menu conversion in both directions, dismissal without mutation, saved type/identities and Undo/Redo; 12.118 s on final local code |
| Sketcher toolbar GUI | Passed 180 synchronous/deferred tool transitions across all five languages and Light/Dark themes, stable geometry and unchanged revision; 16.694 s |
| Shared selection | Native viewer contracts passed (0.41 s); actual feature selection (3.08 s), selection filters (18.58 s) and Sketch dimension entry (47.65 s) passed after the cycle fix |
| Localization | Production source coverage, catalogs and all five language checks passed; 21.992 s |
| Packaging unit tests | 16 run: 14 passed, 2 platform-dependent skips; 1.849 s |

These are finite fixture results, not a claim that every combination is covered.
Conversion of arbitrary non-line revolution profiles, full-turn/hemming shapes
and every external-profile variant has not been established. The ordinary Bend
validator remains authoritative; rejected conversion does not commit a document.
The toolbar-specific matrix checks Selection, Segment, Circle, Rectangle,
Universal Dimension and External Reference tool transitions. It does not itself
re-run every Sketch solver permutation; the native Profile matrix exercises the
affected end-geometry edits and dragging separately.

The additional `zima_cpp_sketch_equal_corner_drag_ui_contract` fails on its first
mouse-driven radius change: requested R 5, retained R 3. The identical test on
the unchanged published 2026112804 executable fails with the same assertion
(9.380 s). This is a pre-existing mouse-gesture verification gap; no solver
change or test weakening was made. Logs are `selection-sketch-gates.log` and
`equal-corner-baseline.log` with the baseline result JSON in the local evidence
directory.

Follow-up: the [corner-drag verification correction](20261129-corner-drag-verification.md)
resolved this gap. The test was reading committed entities during private draft
editing and expected per-gesture document Undo after Properties OK. Actual mouse
drags, both tangent handles, draft history and the final document transaction are
now verified separately; no modeling implementation change was required.

## Committed Windows candidate

The independent Windows candidate was compiled from exact commit
`e79ca6f0414c17de1e27b32b7fb80115c113bbb8`, build `2026112901`. Compilation
initially stopped when the disk filled. Byte-preserving Windows compression
provided space; the standard reuse path verified every staged source against
Git before completing the remaining compilation. GUI, CLI and updater identity
checks agree on the build ID; GUI and CLI report the exact clean source commit.

All 15 mandatory sheet-branch gates passed in 1461.67 s, including the complete
boundary/source-edit matrix (1250.55 s), native conversion (1.76 s), actual
conversion GUI (6.02 s), branch GUI (61.06 s), and all contact/overlap variants.
The exact candidate also passed shaft FEM native (1.46 s), existing FEM GUI
(108.58 s), shaft FEM GUI (5.33 s), and Sketcher toolbar GUI (17.85 s). These
individual durations are observations, not a controlled speedup comparison.

Additional tests on the extracted candidate passed Profile inspection/editing
(15.721 s), Groove (76.527 s), New Document in millimetres (53.187 s) and inches
(52.231 s), ordinary feature selection (2.841 s), and selection filters (6.300 s).
The isolated fixture setup and its initial missing-catalog failure are recorded
in the Groove/New Part matrix. Every original source/runtime checksum remained
unchanged after these checks. The local development executables now match this
candidate; the normal `zima-cad.bat` entry point is unchanged, and the user's
running application was not stopped.

Archive, signature and public-download acceptance passed and is recorded in
the [public release evidence](20261129-release-2901.json). Local raw evidence
includes `candidate-sheet-gates.log` and
`candidate-resume.log` in the evidence directory below.

## Native assets and protected project

The inventory covers 1,247 repository-owned native library files (928,830,696
bytes), including Parts, Assemblies, Drawings, symbols, frames and title blocks.
None contains the extended Profile/FEM fields. All six start templates were
regenerated and reopened with the changed native helper and were byte-identical
to the tracked templates; no version-field-only rewrite was used.

Eleven protected TOYOTA files (1,566,197,577 bytes) were copied and SHA-256 verified
before readback attempts. The five primary Part/Assembly copies are rejected by
the current runtime as unsupported old native formats (Part INI 50 / Assembly
49, versus current Part INI 57 / Part JSON 80). This is a pre-existing format
gap, not successful conversion. No originals were changed and no compatibility
adapter was introduced. The legacy binary .prt is recorded separately by the
inventory. Reopening/modeling acceptance of this older project remains blocked
by that baseline format gap.

Raw logs, fixtures, inventory and screenshots are under the ignored
`build/ui-options-20261129/` directory. Public release acceptance must identify
the exact source commit and packaged binaries separately.
