# Natural frequencies of trusses and frames

## Running the bridge example

Open [Arch-Bridge.prtz](../../www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz), activate **3D frame 1** in FEM and choose **Natural frequencies**. A prior static solution and a force history are optional. Select a row to display a mode. **Start** loops it. The slider pauses and sets the phase. The neutral position occurs at 90° and 270°. The opposite extreme occurs at 180°.

- The table shows up to six free vibration modes in ascending frequency, with physical periods in milliseconds. One uniform mass density applies to every member. The editable default is 7,850 kg/m³.
- The display amplitude is a percentage of the largest axis extent of the analysis mesh. The color scale indicates relative mode amplitude within the selected shape. For pure twist, arms illustrate rotation about the member axis. Neither setting predicts motion under a service load.
- The playback cycle defaults to two seconds. **Save video** exports one displayed cycle at 30 frames per second. The caption includes the calculated frequency and current phase. The exported cycle has the selected display duration.
- **OK** retains the controls for this unchanged active study. **Cancel** restores the camera and discards draft settings. Both restore the previous scene. Neither action modifies the document, the static results or its Undo history. Editing the physical study invalidates the eigensystem.

## Mechanical assumptions

The model solves `K φ = ω² M φ` about the undeformed configuration, without damping, prestress or added masses. The only mass comes from the modeled members. For example, an unmodeled roadway surface contributes no mass. The two example studies differ in applied loads alone, so their frequencies coincide.

The solver uses the static member stiffness assembly, eliminates restrained degrees of freedom and subdivides each frame member at least six times. Circular members use the static solver's transported section axes with an upper angle of 2.5° per element. The chord defines the finite element stiffness. The exact arc length sets its share of mass. Member units are N and mm, so the mass matrix uses density in tonnes per cubic millimetre.

Axial trusses interpolate all translations linearly. Euler–Bernoulli frames use cubic Hermite bending, linear axial motion and linear twist with the polar area moment Iy + Iz. The bending terms follow the [consistent beam mass matrix in section 5.3 of Gavin's structural dynamics notes](https://people.duke.edu/~hpgavin/StructuralDynamics/StructuralElements.pdf#page=31). The model omits transverse shear deformation and bending rotary inertia. A released end has independent rotations and shares translations in both matrices. Zero-energy motion, including free spin of a straight frame member released at both ends, makes the constrained eigenproblem singular. The player rejects such a study.

A single sparse stiffness factorization serves block inverse iteration. Reorthogonalization uses the mass inner product. Rayleigh–Ritz projection retains independent directions for repeated frequencies. Before publication each mode must meet a relative residual of 1e-7 in the inverse stiffness-diagonal norm, measured against the original assembled matrices. A uniform density change rescales mass linearly and frequency by the inverse square root of the density ratio. Playback, seeking and density changes require no further factorization.

## Verification on Windows

The 12 m example has 24 authored joints, 52 members, 292 analysis nodes, 1,742 free degrees of freedom and a member mass of 3,350.901 kg. A separate SI calculation used local beam matrices, four-point Gaussian integration for mass and SciPy shift-invert Lanczos. It applied translational supports only at the four deck corners, with longitudinal translation free at the far end. The native regression uses these frequencies with a relative tolerance of 1e-6.

| Mode | Default mesh (Hz) | Refined mesh (Hz) | Characteristic motion |
| --- | ---: | ---: | --- |
| 1 | 9.29908 | 9.29763 | Both arch crowns sway together laterally |
| 2 | 14.4984 | 14.4989 | Opposite vertical motion in the two halves of the span |
| 3 | 15.8573 | 15.8554 | Lateral bending of the ribs coupled with deck twist |
| 4 | 21.1994 | 21.1988 | Opposite relative phase of lateral bending and twist |
| 5 | 24.1013 | 24.0925 | The two deck edges move together vertically at midspan |
| 6 | 29.5725 | 29.5629 | The two deck edges move in opposite directions at midspan |

The refined calculation doubles the minimum subdivision count and halves the maximum facet angle. All six frequencies change by less than 0.04%. This comparison checks discretization for this example. An actual bridge also requires representative support stiffness, joint behavior and nonstructural masses.

- `zima_cpp_truss_storage_tests` checks a one-element axial bar, a cantilever with repeated bending eigenvalues using the [fixed-free analytical solution](https://mack-blackwell.uark.edu/Research/mbtc-3014-final-report-october-2014.pdf#page=65), an end release, torsional inertia, density scaling, static load independence and invalid or unstable cases.
- `zima_cpp_arch_bridge_example` reloads the supplied model and checks the analytical member mass, supports, frequencies, residuals, mesh refinement and relative directions of the crown and deck.
- `zima_cpp_wire_fem_ui_contract` exercises both the Warren truss and arch, density and period changes, phase symmetry, selection, transport, live theme changes, cached settings, static state restoration and invalidation. Set `ZIMA_VERIFY_MODE_VIDEO=1` for the six additional export and decode checks. A fresh `ZIMA_WIRE_CAPTURE` prefix retains the screenshots and clips.
