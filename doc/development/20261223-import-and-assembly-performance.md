# Import and Assembly performance checks

Windows x64, MSVC Release, OCCT 8.0.1. Source baseline `0cd486933`.
Measurements use isolated copies. No production documents are part of the tests
in the repository. Linux verification is still pending.

## Import into a Part

Run `zima_cpp_import_model_contract_tests --profile-file <file>` on both builds.
The complete import timer includes the native Part history and calculated
viewer packet. It excludes the separate STEP inspection probe, file picker
and first GUI frame. Times below are local samples in seconds.

| Input | Runs per build | Before | After | Triangles | Edges |
|---|---:|---:|---:|---:|---:|
| STEP, 144 Bodies | 3, median | 7.27 | 4.94 | 89,864 | 5,818 |
| STEP, 501 Bodies | 1 | 62.53 | 47.89 | 508,222 | 30,149 |
| IGES, 896 entities | 3, median | 2.83 | 2.42 | 9,068 | 375 |

Body counts, triangle counts, edge counts and reported volumes and surface
areas agreed for each pair. The separate `--capture-file` probes produced
identical serialized body digests for a six-body STEP and for the small IGES.
The 37,994,290-byte IGES did not finish within the observation periods
(306 seconds before, 506 seconds after). No timing comparison is available
for it.

Each import freezes a STEP definition once in local coordinates. Its occurrences
retain individual frames and feature IDs. The repeated colored product test
checks shared B-Rep storage, distinct placements and ownership of face styles.
The Body graph is installed once after insertion. For the 501-body example,
topology capture and archiving went from 20.16 to 6.09 seconds. The final
history calculation and packet preparation still took 35.72 seconds.

STEP matching indexes partner shapes by their underlying OCCT shape and
prefers an exact location. The IGES sewing fallback indexes bounding boxes
on first use. Its search interval conservatively covers the existing pairwise
tolerance. The same geometry checks decide uniqueness. Ambiguous matches
remain unresolved.

## Editing in an Assembly

The navigation fixture had 1,588,531 triangles. Its activation timer includes
event processing and the rendered frame. In individual runs, subassembly
activation took 1.11 seconds before and 0.21 seconds after. Part activation
took 1.25 seconds before and 0.29 seconds after. The occurrence path list
survives metadata refresh only when the source identity and geometry generation
remain current. Appearance values are refreshed independently.

In the active Part, the initial Mirror and Pattern dialogs previously required
7.92 and 7.79 seconds in the command inventory. They each republished the base
scene once. With the complete active Body input retained, the final inventory
measured 0.65 and 0.51 seconds respectively. Opening and cancelling each dialog
required zero base publications and zero mesh uploads. These are command entry
measurements. Explicit geometry calculation on OK is a separate operation.

The final inventory exercised 12 available commands in the active subassembly
and 28 in the active Part. Cancel preserved document state, camera, material
vertices, triangles and face references. The separate Mirror and Pattern GUI
test covered nested reference entry, commit, reopen and Cancel. It caught an
initial loss of the Assembly occurrence prefix in the transient Origin. The
corrected overlay carries that prefix and passed the same test.

For the focused GUI regression, use the Assembly navigation verifier on an
isolated assembly with a nested single-Body Part and an eligible solid source.
Set `ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE` to the copy and
`ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT=part`. Set
`ZIMA_VERIFY_ASSEMBLY_COMMANDS=1`, `ZIMA_VERIFY_ASSEMBLY_ALL_COMMANDS=1` and
`ZIMA_VERIFY_NESTED_COPY=1`. Limit the inventory with
`ZIMA_VERIFY_ASSEMBLY_COMMAND_ONLY=mirrorAction` or `patternAction`.
The verifier checks the Origin frame and occurrence path, selects a source,
compares the preview wire with the expected XY reflection or X translation
in world coordinates, then checks Cancel against the original material,
face identities, camera and document state.
