# Assembly FEM foundations — 2026-12-13

This verifies supporting definitions and solver inputs. Assembly study authoring,
meshing, `.asmz` persistence/conversion and complete GUI analysis are not yet
implemented. These changes are outside the immutable Windows 2026121202 release.

## Numerical checks

`fem_material_tests.cpp` constructs two unit cubes, each split into six affine
tetrahedra, with Young's moduli 1,000 and 2,000 MPa and zero Poisson ratio. The
left end is restrained and the right end receives 10 MPa axial traction.
For both T4 and T10, every node satisfies
`u_x = 0.01 min(x,1) + 0.005 max(x-1,0)` within `2e-8 mm`; lateral movement is zero
within the same tolerance. Every element has `sigma_x = 10 MPa`, with other
stress components zero within `2e-5 MPa`. The total reaction is `-10 N` within
`2e-5 N`. Uniform scalar and per-element material inputs produce exactly equal
displacements, reactions and von Mises values.

The shared interface is separately loaded from either Body's material side.
Explicit owning tetrahedra select opposite outward normals. The independent
solution is `u_x = +/- 0.01 min(x,1)`, stress `+/- 10 MPa` in the restrained
segment and zero stress in the free segment. Both element orders pass the same
tolerances. Missing, mismatched and out-of-range face ownership are rejected.
Coincident regions with separate nodes retain rigid-body motion and are rejected
until restrained or explicitly connected; coincidence creates no implicit bond.
Empty/mismatched material arrays and an invalid later material are also rejected.

Existing native shaft, pressure and thermal fixtures pass against the changed
core and recompiled mesher, including linear/quadratic shaft torsion, six outward
pressure faces, curved/projected regions and 432 thermal/load superposition cases.

## Definition and localization checks

`assembly_fem_definition_tests.cpp` verifies complete nested occurrence paths,
whole-Part and particular-Body selection, explicit condition targets and bonds,
native JSON roundtrip, retained unresolved placement, rejection of overlapping
selections and reversed duplicate bonds, and atomic rejection of malformed input.
The standalone type is not yet a member of `AssemblyDocument` and does not change
the native Assembly file format.

Static catalog checks pass for all five languages: 6,138 merged translation keys
and coverage of 5,664 production translation calls, including both new diagnostic
messages. No new dialog is exposed by this foundation change; live GUI language
switching for the eventual Assembly commands remains to be verified.

## Build scope and retained evidence

MSVC Release compilation used the accepted 1202 SDK and unchanged static
dependencies, with new objects/executables in `build/fem-assembly-1212`. The changed
mesh-region layout required recompiling all mesher/solver consumers in these
fixtures. Unchanged baseline tests used baseline Assembly headers to avoid mixing
the unrelated pending transmission ABI with accepted static libraries.

The normal local Ninja build could not start because its `CMakeFiles/rules.ninja`
had previously been removed. The focused compiler/link checks above passed; they
do not establish a complete current-source application build or Linux execution.
A full clean committed-source build remains required for the final FEM release.

Local logs: `build/fem-assembly-1212/interface-regression.log`,
`build/fem-assembly-1212/definition-check.log`, and
`build/fem-assembly-1212/localization.json`.
