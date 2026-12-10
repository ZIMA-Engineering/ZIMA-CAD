# Spur gear integration verification

Status: native and application acceptance passed on Windows. Signed portable
Windows 2026113006 is published and verified; see the separate
[public release record](20261201-windows-3006-public.md).

## Numerical geometry

The implementation and reproducible research programs are
`cpp/modules/document_core/include/zima/document/gear_geometry.hpp`,
`cpp/research/gear_profile_matrix.cpp` and
`cpp/research/spur_gear_solid_research.cpp`. Equations, conventions and primary
sources are recorded in [the research report](../SPUR_GEAR_RESEARCH.md).

The generated rack envelope supplies the real root. An undercut case retains
the physical root/involute intersection instead of extending the negative
involute branch or substituting a circular fillet. Native cubic B-splines are
adaptively bounded using fourth-derivative intervals; display sampling is not
the source definition. Floating-point interval expansion includes an explicit
libm rounding allowance, not a formal proof for every platform's math library.

Completed checks:

- 756 transverse parameter combinations, including 0 and positive/negative
  25-degree helix angles, pressure angles 14.5/20/25 degrees, varied shifts and
  rack-tip radii. 634 accepted profiles, including 274 with undercut; 38 pointed
  tooth tips and 84 unusable radius combinations were rejected. Maximum sampled
  curve error was 0.000229479 mm. Total matrix time was 1988.86 ms on this host.
  This is transverse geometry evidence, not completed helical-solid support.
- Complete external solids with 8, 12, 14, 17, 20 and 40 teeth; independent
  retained-cutter checks, single-solid validity and volume comparison against
  an analytic-section Green integral. B-spline volume integration uses the
  existing adaptive Gauss-Kronrod path, including knot intervals.
- The 14/40 and 15/40 pairs at the same 55.3 mm center distance, with module
  2 mm, fixed mate and explicitly different pinion corrections. Both loading
  directions, nominal tooth thickness and nonzero thickness reductions were
  checked. Analytic contacts, 181-phase boundary sampling and three OCCT Common
  samples per configuration passed. A deliberately reduced center distance
  produced detectable penetration. STEP readback preserved two valid solids and
  volumes. These finite collision samples are not a proof over all possible
  gear inputs, nor a strength/manufacturing-grade certification.

## Native feature lifecycle

`cpp/tests/mech_gear_geometry_tests.cpp` tests the real native Sketch, ordinary
blank, subtractive tooth-space Feature and circular Pattern paths.

The first native run passed all nine combinations of 8/20/40 teeth and widths
10/0, 0/10 and 7/3 mm. It verified a valid solid, known section volume, actual
end positions, native readback and fresh regeneration. Complete per-fixture
times (including save/reopen and a second calculation) ranged from 1864.832 to
13451.755 ms; these are not single-command UI timings.

The final nine-solid matrix passed in 53.23 s. The expanded compound test passed
in 18.02 s, covering parent/child creation, stable identities, repeated widths,
unchanged OK without calculation or Undo, Undo/Redo, Parameters/Relations,
integer validation, value locks, read-only dimensions and failed confirmation.
These are complete test-suite timings, not single-command performance promises.

Whole-Origin references, an offset, reference loss/repair and native readback
retain the actual gear and child frames. Three additional spatial rotations
(31/-23/17, -42/18/-67 and 0/90/17 degrees) pass incremental and cold regeneration,
independent volume checks, exact persisted-history comparison and physical-frame
comparison. Generated children consume the ordinary placement canonicalization
and Pattern own-Origin resolver. The shared placement solver is unchanged.
Unused linear Pattern directions are disabled for the purely circular feature.

The resulting-outline preview uses the existing native Sketch root/flank curves,
two end wires and longitudinal junctions. It excludes the blank circle and cutter
overshoot. Eight section/width/phase cases check its native curves and every
placed preview point against an independently transformed baseline. Rendering
the transient sector in local XY before placement fixes a doubled transformation
in the initial preview; no solid calculation is used for preview or selection.

## Application acceptance

- The actual Qt gear GUI test passed in 40.70 s: creation and Cancel, shared
  whole-Origin placement, numeric correction, middle-button confirmation,
  grouped Tree, View selection and Tree synchronization, double-click inspection,
  read-only diameters, two mouse-driven width edits, repeated positive-only,
  negative-only and two-sided widths, unchanged OK, failed confirmation,
  Undo/Redo and native reopening. Observed creation was 2216 ms; opening and
  confirming unchanged Properties was 378 ms with zero calculation/Undo changes.
- Drawing Show/Erase offers the reference/pitch circle as an independent Axis,
  separate from its diameter dimension. Nine projection/scale cases verify
  analytic circle/ellipse points, native persistence, source changes and source
  loss without OCCT. Two Assembly occurrences retain distinct source identities.
  GUI creation, Undo/Redo, persistence and PDF/DXF output passed. The rendered
  PDF was inspected: the pitch circle is a centerline and the four diameters
  and pressure angle remain separate dimensions. No center-distance annotation
  or additional 3D Axis is introduced.
- Five-language translation coverage and live controls, including the Show/Erase
  pitch-circle label, passed in 18.88 s. New strings are translated in cs/en/de/fr/ru.
- Related Mirror annotation, Drawing annotation, Keyway, Groove and straight-sided
  Spline native gates passed. The existing shared placement contract is consumed,
  not specialized or rewritten for gears.
- Six native start templates were rewritten/reopened with the current serializer
  and remained byte-identical. The new-document GUI context gate passed (17.09 s).
  All 1,255 factory native assets passed the current reader. Existing assets
  contain no gear definitions; no factory conversion is required by the added
  optional feature type. User settings and custom bending data are excluded
  from the release change.

The packaging recipe runs the complete gear geometry, compound and GUI gates
against the committed release source. Portable signing, 34 packaged GUI cases,
factory assets, public downloads and current/previous updater checks passed for
2026113006; their exact artifact identity and timings are in the release record.

Final local rerun after the Pattern-frame correction: all four gates passed
(whole-gear matrix 55.72 s, compound 17.36 s, start-template GUI 57.37 s and gear
GUI 42.19 s; total 172.66 s). The packaging Python suite passed 14 applicable
tests; its two Linux-only tests were skipped on Windows.

The protected project's current 11 native files matched the existing recoverable
ZIP and manifest before work. Reader checks of all 11 isolated copies reported
their already unsupported older native formats; successful production-model
reopening or operation compatibility is not claimed. Original hashes remained
unchanged. Completed disposable read-test copies were removed after hash checks
to recover disk space; the results, manifest and recoverable backup remain.
Do not overwrite originals or add migration adapters as part of gear authoring.
Windows verification does not substitute for a Linux
build/run. Both platforms share the same implementation and OCCT 8.0.1 pin.

Ignored local evidence is under `build/gear-research-20261130`: matrix, solid,
native and compound results plus build logs. Tests and this record, rather than
those disposable logs alone, retain the reproducible verification contract.
