# FEM: released scope and remaining work

## Assembly FEM in Windows 2026121301

Use the [Assembly guide](guides/assembly-fem.md) and
[selection and calculation scope](development/20261212-assembly-fem-selection-scope.md).
Linear static studies use T4 or T10 meshes. Whole occurrences and individual
resulting Bodies retain their identity and Part material. Explicit bonded
pairs transfer load at a common surface. Placement constraints alone do not
connect the meshes. Assembly studies do not provide the Part thermal modes
described below.

## Part FEM baseline from 2026-11-22

**Basic FEM is implemented and available in signed
Windows [2026112205](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026112205).**
Older entries describing FEM as only a proposal are superseded by this status.
The release tag and portable package contain the complete matching C++ source;
`main` is the normal development and push branch as agreed on 2026-12-10.

## Available workflow

Create a FEM Body within a Part, select its source Body, assign the Part material
and choose the analysis in FEM Body properties. Define conditions, explicitly
generate the volume mesh and run Calculation from the right FEM toolbar.

| Area | Delivered capability |
| --- | --- |
| Mechanical analysis | Small-displacement, isotropic linear-elastic statics with restraints, forces and pressure; pressure can use Body faces or bounded planar/projected Sketch areas. |
| Thermal analysis | Steady-state conduction using the Part material's conductivity, surface heat power on Body faces or bounded planar/projected Sketch areas, ambient temperature and uniform exterior convection. |
| Thermal expansion | Optional one-way small-strain coupling using the material expansion coefficient, stress-free reference temperature and mechanical restraints; heating-induced displacement and stress. The separate thermal mode excludes force and pressure; combined mode includes them. |
| Combined analysis | One-way steady-state thermal expansion plus force, pressure and mechanical restraints in one calculation, including overlapping projected load regions. |
| Distance measurement | Persistent references to two measurement points; original distance, deformed distance and signed change, independent of magnification/animation, with reference repair and remeshing checks. |
| Meshing | Native Gmsh tetrahedral volume meshing of the actual solid, including quadratic T10 elements, validity checks and explicit mesh/solver progress. |
| Results | Displacement, von Mises stress and temperature color maps, extrema and point inspection; static deformation animation with magnification and an optional transparent original. |
| Measurement point | A separate placed FEM object with persistent position/references. Mechanical results report ΔX, ΔY, ΔZ and total displacement; pure thermal results report temperature, and enabled thermal expansion reports both. Moving the point reuses the solution and interpolates within the T4/T10 element without remeshing. |
| Document workflow | Native FEM definitions, settings, conditions, measurement points and distances, with creation/editing, Cancel, Undo/Redo and save/reopen checks. |

## Verification and publication

- [Combined FEM and distance workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_COMBINED_AND_DISTANCE.md)
- [Combined FEM verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-combined.md)
- [Thermal expansion workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_THERMAL_EXPANSION.md)
- [Thermal expansion verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-expansion.md)
- [Thermal and measurement workflow](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/FEM_THERMAL_AND_MEASUREMENT.md)
- [Mechanical pressure verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-pressure.md)
- [Displacement and stress result verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-results.md)
- [Deformation animation and inspection verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-result-inspection.md)
- [Thermal equations, measurement interpolation and GUI verification](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/ZIMA-CAD-2026112205/doc/verification/20261122-fem-thermal.md)
- [Signed Windows publication evidence](https://github.com/ZIMA-Engineering/ZIMA-CAD/blob/0add2820f4c0eb65e492363ce8cd25a84e6c6051/doc/verification/20261122-windows-2205-publication.json)

The published package passed native/GUI checks, loading of 1,185 factory assets,
signature/trust checks, fresh public download verification and production-updater
verification. These are finite Windows checks, not a claim that every geometry,
load combination or mesh resolution has been validated. Windows and Linux share
the implementation; native Linux execution of this delivery remains unverified.

## Current limits

Thermal expansion is optional and uses mechanical restraints. It is one-way,
steady-state, small-strain thermoelasticity with constant isotropic properties.
Measurement points show temperature and the resulting displacement together.
Combined mode includes mechanical force and pressure; the coupling remains
one-way and does not feed deformation back into heat transfer.

Contact, plasticity, actual dynamics, transient heating, remote radiation,
prescribed-temperature boundaries and temperature-dependent material properties
remain separate work. Deformation animation illustrates a static load case;
it is not a dynamic simulation. Meshing quality does not by itself establish
solution accuracy: model-specific refinement and convergence checks still matter.
