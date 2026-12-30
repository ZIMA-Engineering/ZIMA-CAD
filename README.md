# ZIMA-CAD — A Different Philosophy of Parametric CAD

**I’m building ZIMA-CAD based on my own experience as a mechanical design engineer.**

My main goal is to **keep dependent features intact when the geometry they
reference changes.**

[ZIMA-CAD Social Contract](#zima-cad-social-contract)

### 1. Features that survive broken dependencies

Imagine creating Extrude 1 and then placing Extrude 2 on one of its faces.

Now delete Extrude 1.

In ZIMA-CAD, Extrude 2 does not have to disappear or fail. It remains in the
model, retains its last placement, and simply loses the missing references.

You can reconnect it to completely different geometry whenever you want.

This is one of the fundamental principles of ZIMA-CAD.

### 2. Topology based on original geometry

ZIMA-CAD has its own topology reference system, independent of OpenCascade's
face and edge numbering.

For example, if Extrude 2 is attached to a face of Extrude 1, you can modify the
extrusion directions while keeping Extrude 2 attached to the correct original
face.

This is particularly useful when changing the direction or construction of
shafts and other mechanical components.

### 3. Independent extrusion directions

An extrusion can have two independently controlled directions.

One direction can be straight while the other uses rotation. The system is
designed to handle these configurations within the same feature.

### 4. One universal Feature command

Instead of treating every geometric operation as a completely separate object
type, ZIMA-CAD uses a unified **Feature** concept.

A Feature can represent a point, axis, sketch, solid extrusion, thin extrusion,
or surface.

Its type can be changed later without having to recreate the entire element
from scratch.

### 5. Powerful construction references

ZIMA-CAD supports associative construction axes derived from sketch geometry,
including automatic axes of circles.

It also allows reference placement using geometric centers, including the
combined centroid of multiple closed regions or the centroid of individual
closed regions.

These capabilities provide considerable flexibility when constructing complex
mechanical parts.

### 6. Familiar CAD interaction, different foundations

ZIMA-CAD still offers the familiar workflow expected from a modern mechanical
CAD system:

- Double-clicking features to display and edit driving dimensions
- Parametric sketches and relationships
- Family Tables and Relations
- Associative technical drawings
- Bills of materials (BOM) and drawing title blocks
- Localized engineering parameters and metadata, including part name, date,
  raw stock, material, and other properties

### My vision

I believe a mechanical CAD system should allow engineers to change their minds
during the design process without constantly repairing broken feature histories.

**The model should adapt to the engineer — not force the engineer to rebuild the
model.**

That is the philosophy behind ZIMA-CAD.

ZIMA-CAD is developed as a C++/Qt application with OCCT used only for explicit
solid-model calculations. The active implementation lives in [`cpp/`](cpp/).

## ZIMA-CAD Social Contract

[Čeština](https://zima-cad.org/0100-social-contract/0000-index/index_cs.html) ·
[English](https://zima-cad.org/0100-social-contract/0000-index/index_en.html) ·
[Deutsch](https://zima-cad.org/0100-social-contract/0000-index/index_de.html) ·
[Français](https://zima-cad.org/0100-social-contract/0000-index/index_fr.html) ·
[Italiano](https://zima-cad.org/0100-social-contract/0000-index/index_it.html) ·
[Polski](https://zima-cad.org/0100-social-contract/0000-index/index_pl.html) ·
[Русский](https://zima-cad.org/0100-social-contract/0000-index/index_ru.html)

I believe that creating free software is important for the sustainable
development of society. When source code is open, people can learn from it, fix
bugs and pass on what they have learned. The next generation can build on what
the previous generation created and improve it.

**As the author of ZIMA-CAD, I pledge that it will always remain free and open
source software.** I will publish the source code under the [GNU GPL](LICENSE),
version 3 or, at the user’s option, any later version.

Everyone can use ZIMA-CAD for personal and professional work, study how it
works, modify it and share it with others under the terms of the license.

One day I may no longer be able to continue development. If that day comes, I
want anyone to be able to take the source code and carry on where I left off.

*With love for mechanical engineering*<br>
**Vladimír Zima**<br>
Author of ZIMA-CAD

## Implemented capabilities and remaining work

**[ZIMA-CAD 2026121302 for Windows x64](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121302)**
includes fine and involute splines, the [AI console](doc/AI_CONSOLE.md),
[MCP over stdio](doc/MCP.md), File Manager context Open, Drawing template
fixes and portable BOM references. See the [verification record and known
issues](doc/verification/20261213-windows-1302-public.md).

**Assembly FEM** lets you select whole Part occurrences or individual resulting
Bodies. A linear static study uses the material of each source Part. Explicit
bonded pairs connect Bodies across a shared surface. See the
[Assembly FEM guide](doc/guides/assembly-fem.md).

It includes Part FEM Bodies, volume meshing, linear-elastic static analysis with
restraints, forces and pressure, and steady-state thermal analysis with surface
heat power and ambient convection. Results include displacement, von Mises
stress and temperature color maps, deformation animation and placed measurement
points. Optional thermal expansion adds heating-induced displacement and stress;
measurement points report temperature and displacement together. Combined
thermal-mechanical analysis adds force and pressure to thermal expansion, and
distance measurements report the physical change between two measurement points.
See [FEM status, supported scope and verification](doc/FEM_STATUS.md).

**Render is implemented for calculated Part Bodies.** Cameras, point lights and
sun lighting produce background snapshot renders in a separate gallery tab.
Images can be explicitly retained inside the Part and exported as JPEG/PNG.
See [Render usage and limits](doc/RENDER.md) and
[Windows acceptance](doc/verification/20261123-render-and-hole-properties.md).
The agreed [CAM workflow](doc/CAM_BODY_DESIGN.md) remains future work.

**Family Table is implemented**, including native Part/Assembly variants, shared
parent-file storage, dimension and presence overrides, Assembly insertion and
replacement, and Drawing variant selection. See the [Family Table guide](doc/FAMILY_TABLE.md).

The application also includes parametric Sketcher, multibody Parts, combined
Extrusion/Revolution Features, 2D/3D/helical Sweeps, surface tools, sheet-metal
modeling and unfolding, Assemblies, technical Drawings, Relations, native
libraries, and shared GUI/CLI commands. Each feature has documented boundaries;
this list does not claim every future extension or solver case is complete.

See [current project status](doc/PROJECT_STATUS.md) for the maintained distinction
between implemented tools, development changes awaiting release, and planned work.
[ROADMAP.md](ROADMAP.md) records the current order and dated design decisions.
The current [Feature direction verification](doc/verification/20261022-feature-side-reversal.md)
documents physical side reversal with stable parameter panels and logical
Start/End, together with the factory and release acceptance boundary.

## After the Windows 2026122802 release

See the [Windows verification record](doc/verification/20261228-hoses-and-seams.md) for tested geometry and remaining limits.

- Use [Hose or cable](doc/guides/sweep.md#hose-or-cable) for an open solid sweep with fixed guides, a minimum bend radius and linear travel at the last end.
- A [resistance seam](doc/ASSEMBLY_WELDS.md) can bond two sheet faces along an Assembly Sketch in Solid FEM. The symbol is also available on its own.

## Development build, 2026-12-28

- [CAD exchange](doc/development/20261228-cad-interchange.md) adds optional
  SolidWorks Part and Assembly conversion through OpenSWX, Fusion F3D and
  Inventor IPT conversion through MitCad, and checked recovery of selected
  extrusions. See the [import instructions](doc/IMPORT_COMMANDS.md) for setup.
- [IFC coordination](tools/ifc/README.md) imports a building file as a
  grouped reference snapshot. A separate experimental tool can export
  selected technology with IFC4 meshes, analytical straight pipes, materials,
  systems and ports.
- Activate the filename to see document tools. The [Simulations](doc/development/20261228-simulations.md) group opens FEM, CFD, Analysis and Assembly Mechanisms. Inspect vorticity and Q or combine pressure resultants from distinct bodies.
- [Component inputs](doc/RELATIONS.md#component-inputs) carry a typed angle or length from an Assembly through a subassembly to an explicitly enabled Part on Regenerate.
- [Screw flight](doc/development/20261228-screw-flight.md) produces an independent formed Part, a sheet blank or a cutting DXF with diameter corrections and an optional single slit.
- Direct reversal of a simple one-sided extrusion can reflect eligible [dependent cap and side profiles](doc/verification/20261228-dependent-extrusions.md), including arcs, ellipses, splines and supported projected face references.
- Assembly Mirror and Pattern can follow a [complete frame](doc/guides/assembly.md#trim-and-reuse-frame-members) as its membership changes. Dissolve keeps the current members as individual sources. Saving writes Assembly format 69 (payload 83).

## Build and run

The C++ build requires CMake 3.24+, a C++20 compiler, Qt 6.5+ (Core, Gui,
Widgets, OpenGL, OpenGLWidgets, Svg and Network, plus CorePrivate), OpenSSL 3,
the patched OpenCASCADE 8.0.2 SDK, and nlohmann_json 3.11+. On Windows, use the pinned vcpkg setup through the repository script:

```powershell
./tools/build-windows.ps1 -Configuration Release
./zima-cad.bat -w Projects
```

Linux `linux-runtime-*` presets use the native SDK under `build/native-sdk/occt-8.0.2`;
the historical preset names do not imply a Python runtime. Provision the native
Qt/OCCT dependencies on the supported Linux host before configuring. Follow the [Linux handoff](doc/LINUX_RELEASE_HANDOFF.md)
on Linux to select compatible native Qt/OCCT dependencies and verify the build.
Do not lower dependency version checks to fit an older installed kernel.

The root launchers `zima-cad` and `zima-cad.bat` start the C++ application.
They prefer a Release build and fall back to the Debug build.
On Windows, run `tools/create-windows-shortcut.ps1` after building to create
(or refresh) the desktop shortcut. It targets the GUI executable directly and
opens no console. The batch launcher starts the application without waiting;
for command-line verification invoke the executable directly.
Run `tools/register-windows-file-types.ps1` to register double-click opening
for the current Windows user. Every external file launch and Window > New
Window starts an independent, numbered process. See
[Multiple instances](doc/MULTIPLE_INSTANCES.md).

Signed portable releases carry their own native runtime, resources and source.
Windows and Linux may publish independently; a Windows archive does not provide
a Linux runtime. User configuration and projects live outside version directories.
See [native distribution](doc/NATIVE_DISTRIBUTION.md),
[updates](doc/UPDATES.md) and the [user manual](doc/USER_MANUAL.md).

The latest published signed Windows release is
[2026121101](https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/tag/ZIMA-CAD-2026121101).
It adds continuous CNC herringbone and four other gear families, real threads,
Assembly component Parameters and streamed console replies. File Manager and
measured modeling/physical-analysis improvements are included. All 26 mandatory
gates, ten packaged GUI cases, 1,705 factory loads,
signed smoke, public downloads and current updater checks passed.
See [release notes](doc/releases/2026121101.md) and
[public acceptance](doc/verification/20261212-windows-1101-public.md) for scope and remaining limits.
`main` is the normal development and push branch. Release tags and portable
packages retain their exact committed source. Shared Windows/Linux code remains
pinned to OCCT 8.0.2.
The [current status](doc/PROJECT_STATUS.md) separates released scope and remaining
work. Linux verification follows the separate handoff.

For an experimental Mac build, start with the
[macOS build handoff](doc/MACOS_BUILD_HANDOFF.md). It covers the known
3D controller portability issue and the native dependencies. A macOS build
has not yet been verified.

The measured
[performance record](doc/performance/20261028-background-analysis-and-history-cache.md)
also preserves the parallel-history redesign gate. A representative late Solid
Fillet still has an approximately 26-second dependent suffix, and production
history batching remains disabled until exact topology/reference equivalence is
proved.

## Command line

The `zima-cad-cli` executable runs the shared CAD commands without a desktop window.
It still uses Qt for graphics and export, including an offscreen platform.
The Windows build script builds it alongside the desktop application:

```powershell
./tools/build-windows.ps1 -Configuration Release
& ./build/cpp-windows-release/zima-cad-cli.exe --help
& ./build/cpp-windows-release/zima-cad-cli.exe --working-directory ./Projects --command "documents"
```

Use repeated `--command`, a UTF-8 `--script`, or `--stdin`. Each command returns
one JSON object on stdout; diagnostics use stderr. Batches stop on the first
error by default and never save implicitly. Sketch and profile commands create,
inspect and edit geometry through the same model transactions as the GUI,
including locks and Undo/Redo. Dimensions are explicitly in millimetres.

Part Modeling uses one [Feature command](doc/UNIFIED_FEATURE_TYPES.md) with
Point, Axis, Plane, Sketch and combined Extrusion / Revolution types.
The former six basic solid primitives have been removed, including their
commands and native-file support.
See [CLI usage and configuration](doc/CAD_COMMAND_LINE.md).

On `main`, open **AI** on the toolbar or enter `ai` in the desktop console
(`codex` remains an alias). Configure Codex, local dictation and permissions
in **Settings > AI**. You can point to objects in the active Part or Assembly.
By default each change needs review. Writes stay within the working directory
and exclude protected catalogues.

See [AI console setup and behavior](doc/AI_CONSOLE.md).

External assistants can launch the [local MCP server](doc/MCP.md) with
`zima-cad-cli --mcp`. It starts a separate read-only CAD workspace. Enabling
writes requires an explicit project directory and `--mcp-write`.

## Native application and runtime

The Python implementation was removed on 2026-09-15 at the user's request.
Historical source remains in Git; it is not a supported application or release
input. C++ is the only product implementation. Python may still be used as a
developer tool, without becoming an application dependency.

The old Conda runtime was removed. Native Linux releases have separate
verification records in the Linux handoff; this Windows release audit does not
claim a new Linux build or desktop test. See the
[versioned distribution and cleanup plan](doc/DISTRIBUTION_CLEANUP_PLAN.md).

## Verification

```bash
cmake --build build/cpp-debug
ctest --test-dir build/cpp-debug --output-on-failure
```

See [native architecture](doc/CXX_ARCHITECTURE.md),
[native behavior](doc/NATIVE_BEHAVIOR_CONTRACT.md) and
[Linux release handoff](doc/LINUX_RELEASE_HANDOFF.md).

Current modeling tools and interaction contracts:

- [User manual](doc/USER_MANUAL.md)
- [Holes from Sketch segments](doc/HOLES.md)
- [Automatic/manual work planes](doc/WORK_PLANES.md)
- [Assembly rotation arm](doc/ASSEMBLY_ROTATION_HANDLE.md)
- [Shared GUI/CLI command coverage](doc/CAD_COMMAND_COVERAGE.md)
- [View geometry measurement and persisted measurements](doc/MEASUREMENT.md)
- [IGES/DXF import into Parts and Assemblies](doc/IGES_DXF_IMPORT.md)
- [STEP import and export](doc/STEP_IMPORT_EXPORT.md)
- [Multibody Part and Boolean operations](doc/MULTIBODY_AND_BOOLEANS.md)
- [Mirror and Pattern: linked body and component copies](doc/MIRROR_AND_PATTERN.md)
- [Save As: model and drawing copies](doc/DOCUMENT_COPY.md)
- [Family Table: native Part/Assembly variants and Drawing selection](doc/FAMILY_TABLE.md)
- [Surface Extrusion and Revolution](doc/SURFACE_PROFILES.md)
- [Application tools, Insert menu and document tabs](doc/APPLICATION_TOOLS.md)
- [Sheet Metal, bends, unfolding and refolding](doc/SHEET_METAL.md)
- [3D Sweep: Loft, Thin, and trajectory references](doc/3D_CURVE_AND_SWEEP.md)
- [Threaded openings](doc/THREADED_OPENING.md)
- [External shaft threads](doc/SHAFT_THREAD.md)
- [Helical Sweep](doc/HELICAL_SWEEP.md)
- [2D Sweep: planar paths, Loft, and Thin](doc/SWEEP_2D.md)
- [View and Tree highlighting](doc/MODELING_INTERACTION.md)
- [History reordering](doc/HISTORY_TREE_REORDER.md)
- [Sketch constraint activity](doc/SKETCH_CONSTRAINT_ACTIVITY.md)
- [Drawing templates, embedded PNG/SVG logos, and BOM regions](doc/DRAWINGS.md)
- [Numeric value locks and one-shot reference capture](doc/NUMERIC_VALUE_LOCKS.md)
- [Czech, English, German, French, and Russian UI translations](doc/LOCALIZATION.md)
- [Mass, material density, document units, and Parameters](doc/PHYSICAL_PROPERTIES.md)

All project documentation must be maintained in English. See the binding
[documentation language rule](AGENTS.md#documentation-language-mandatory).
