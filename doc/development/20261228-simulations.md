# Simulations and result exchange, 2026-12-28

## What runs today

Activate the file for the document tools, or use **Activate** or a double-click in the Tree. The Part and Assembly model rows have their own context. **Simulations** contains Mechanisms in Assemblies, FEM, CFD and Analysis. Entering a group does not create a study.

**Analysis → Combined pressure loads** reads accepted external 3D flow studies from the current session. Select one or more computed studies. Each transfers a force in N and a moment in N·m about its own reference point, expressed in the document axes. The inspector reports their sum about the document origin. It checks the study settings, owning document runtime, source identity, geometry, placement and length scale. The moment about O is `M_O = M_P + (P - O) × F` with positions in metres. Only one selected study may load a given occurrence and Body. Different occurrences of the same source are distinct. These are separate pressure estimates. They do not model mutual flow interference or shear. Results and checkbox selections are transient. Solve again after reopening.

The 3D flow viewer adds a vorticity section and an adjustable Q isosurface coloured by vorticity magnitude. The potential-flow solution has one velocity per tetrahedron. A distance-weighted linear fit to cell-centre differences over two face-neighbour rings reconstructs the gradient in SI units. Rank-deficient stencils have no value. The viewer interpolates volume-weighted nodal Q on tetrahedra using the section triangulator. For velocity gradient A, `Q = ((tr A)² - tr(A²))/2` and `ω = curl u`. A unit-speed field supplies the derivatives once. Inlet speed scales ω linearly and Q quadratically. See [Q](https://doc.openfoam.com/2312/tools/post-processing/function-objects/field/Q/) and [vorticity](https://doc.openfoam.com/2306/tools/post-processing/function-objects/field/vorticity/).

These diagnostics do not validate turbulence, separation, drag or vortex shedding. A potential field should have zero curl away from prescribed singularities. Resolution, cell jumps and reconstruction can produce apparent vortices. Compare several mesh sizes before interpreting the plot. A positive Q value alone does not establish a physical vortex.

## Existing ownership and reuse

| Owner | Published information | Boundary |
| --- | --- | --- |
| `document::FemDefinition` and `assembly::FemStudy` | Part conditions, Assembly source paths, bonded connections and welds | Use the published body and source identity, independent of CAD selection or visibility |
| `FemStaticResult`, thermal results and `fem_probe.hpp` | Displacements, stress, temperature, point interpolation | Retain mesh association, component order and units |
| `document::CfdStudy` and `TunnelSession` | Native definitions and transient tunnel calculation | No solved mesh in the native definition. A different domain invalidates reuse |
| `flow::VolumeFlow` and `airfoil_mesh.cpp` | Cell velocities, boundary pressure integration, streamlines, airfoil pressure mapping | The existing airfoil transfer is specific to its section and mesh |
| Mechanism definitions, `MechanismMotionController` and `LoadHistory` | Occurrences, motion, axes and prescribed histories | Distinguish angular sampling from seconds and prescribed motion from free dynamics |
| `viewer::MeshView` | Scalar range, palette, display mesh, edges and caption | One active result range today. Display triangles do not define load supports |
| [Simulation results](../../cpp/modules/kernel_api/include/zima/simulation/result.hpp) | Solver-independent load records, moment transport and duplicate checks | Current implementation covers static resultants in one document frame |

## Next interfaces and execution order

1. Keep Analysis inside Simulations. Place combined runs, result visualizations, sections, probes, charts and animations here. A view refers to a study, a run and a quantity. Scale, clipping, opacity, visibility, time selection and the palette belong to the view. Provide multiple layers with separate ranges. Changing them must never solve physics.
2. Extend the common result with an immutable run identity, source generation, geometry region, time in seconds, reference frame, mesh revision, units, validity and provenance. Distinguish node, cell, integration-point and boundary data. Scalar, vector, symmetric or full tensor, pose, displacement, force and moment require distinct adapters. Keep exact authored geometry separate from deformed result meshes. Publish native definitions only after a format and compatibility review.
3. An explicit one-way run validates named input and output ports, units, frame handedness, mesh coverage and source revisions, then sorts the dependency graph and rejects cycles. Begin with CFD pressure and shear to FEM. Transfer by area and check total force and moment before and after mapping. Stop on uncovered regions, stale results or conflicting sources. Preserve previous results with a stale indication.
4. Add FEM displacement to CFD, CFD loads to Mechanisms, prescribed poses and velocities back to CFD, mechanism loads to FEM, compliance to Mechanisms and CFD boundary fields to another CFD run. Use a single owner for each region and physical contribution. Rotate vectors and tensors, transport moments, and transform points with translation. A solver receives input data without calling its peer.
5. For explicit iterative coupling, collapse a declared feedback group into one graph node. Set tolerances per quantity, relaxation, maximum iterations and an error policy. Transient runs need synchronized time windows, bounded interpolation, substeps, checkpoint rollback, convergence and cancellation. Publish only accepted steps. Keep the last valid state on failure.
6. Extend CFD with validated internal and external viscous flow, thermal and density fields, turbulence closures, pressure losses, mass and volume flux, lift and drag coefficients, and parameter sweeps. Add vectors, multiple streamlines, volume rendering, time probes and charts. Reuse scalar isosurfaces for a two-phase volume fraction. Define two media, gravity, boundary conditions and an initial level. A displayed α = 0.5 surface is a field contour.
7. Validate six-degree-of-freedom motion with individually prescribed or constrained axes and moving or overset meshes. For the sailing example, air and water loads on disjoint regions feed one rigid-body update. Feed position, orientation and velocity back to both domains. Account for gravity, buoyancy and surface pressure once. Use a single two-phase domain when the fluids must interact directly. Verify equilibrium draft, heel, trim, leeway, speed and wave response against reference cases.

Steps in this section are a development plan. The pressure inspector performs no feedback iteration and does not change model geometry.
