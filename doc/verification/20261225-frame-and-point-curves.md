# Frame structures, point trajectories and intersecting limits

## Scope and compatibility

The Assembly command uses immediate occurrences in a saved Assembly. The [design and implementation notes](../development/20261225-frame-structure.md) distinguish the planar subset from future work. The native extensions use Part 74/97 and Assembly 65/79. Older documents keep their existing results. Loading never upgrades an original on disk. A frame stores its selected Sketches, segment and point IDs, last solved endpoints, independent settings, cut signatures, gaps, occurrences and optional master links. Native Part files contain the actual geometry and internal cutting planes.

In a Part, select **Curves** for isolated non-construction Sketch points. Extrusion uses lengths. Revolution uses a common axis, specified angles or a complete turn. The two sides can have different lengths or angles. Mixed travel types and target-limited point motion are outside this subset. An isolated point on the rotation axis cannot create a curve. Full circles have no artificial endpoint references. Open endpoints retain their logical Start and End identities when direction changes. The curve has an exact linear or rational quadratic definition.

Opposed Up To branches on one closed section can remove a portion of the neutral section. The new path uses exact supporting planes, opposite travel and two retained half spaces. Revolutions require a single local solution on each trajectory within a quarter turn on either side. Existing paths handle other cases. This coverage does not certify multi-patch limits, general curved target surfaces or ambiguous major-angle solutions.

## Native checks on Windows

Thirteen selected Release CTest targets passed. They cover frame layout, point profiles, metadata commands, extrusion limits, ordered limits, limit parameters, rotation axes, edit preparation, Family Tables, Sketch trusses, Assembly FEM storage, V pulleys and modelled threads. The last two include compatibility checks. The complete native suite was outside this pass.

- The layout tests cover unequal widths, oblique and reversed joints, normal clearance, corrections, through-members, crossings, a short brace and a 1,000-position matching example. The example measures graph preparation, nominal solution and matching only.
- The point profile test uses four points, both direction choices, a reversed Sketch axis, a dependent axis lookup, full turns, unsupported on-axis points, reordered Sketch storage, a native round trip and Undo/Redo. It checks the analytic circle and arc lengths independently.
- The same executable builds disposable members from the factory RHS 20 × 10 × 2 Part. At a 100 mm centre span the expected blank lengths are 100, 120 and 110 mm for square cuts, mitres and turned mitres. A short brace leaves a 24 mm envelope. Checks include local cut planes, source identity, unchanged library file, volume, length, stock text, mass and regeneration after reopening.
- A square-ended member whose correction would consume a complete extrusion branch is flagged for review. Both nominal lengths stay positive for automatic generation. Angled cuts can still cross the section as in the short brace example.
- The intersecting-limit cases use a rectangle, a hollow region and a thin wall. The test compares volumes to the independent section areas, checks retained vertices and distinguishes two disjoint intersection edges. A separate numerical integral checks the revolved volume.
- An analytical wire check covers contact with both planes at zero length for a surface, three thin-wall modes and a closed solid. The editor uses the exact wire for opposed solid or thin limits that may remove part of the cross-section.
- The ordered-limit regression identified three Body calls on one changed terminal relief after its preview. Preparation attempted to batch a single new solid with an empty preceding material and fell back to ordinary history. Skipping dependency batching for a terminal edit restored one Body call for changed OK. Unchanged OK and Undo/Redo added none. The edited placement input matrix also passed. Cold reconstruction still uses the previous scheduling policy.
- A disposable read, evaluation, save and reopen pass covered 472 semi-finished stock files and 23 heads. All 495 retained their authored definitions, boundary counts and final volumes. Existing library files were left in their original format. No FORM or other factory model uses the new point result or frame definition.
- The six empty millimetre and inch Part, Skeleton and Assembly start templates were rewritten with the native serializer and reopened. The three v9 fixture checksums matched the committed manifest. The protected production project was unavailable at its designated path. Its original files were not accessed or converted.

## GUI checks

All seven selected offscreen Windows CTest targets passed, covering the ordered and cylindrical limits dialogs, Family Tables, localisation, new documents in millimetres and inches, and the frame dialog. The translation check exercised the curve option and all seven language catalogues. The seasonal startup decoration was removed from the wordmark renderer.

The frame check uses two Assembly Sketches, a rectangle and the actual properties dialog in seven interface languages. It exercises preview and Cancel, four positions sharing two generated Parts, changed corrections, incompatible matches, unpairing, gap edits, unchanged OK without a geometry call or revision change, native reopen, regeneration of the member cuts, dissolution and Undo/Redo. Added and reordered segments retain earlier identities. A removed segment blocks confirmation without moving or dropping the previous components.

The Family Table check opens an Assembly from disk, cancels and reopens the picker, opens a variant again without duplicating its tab, closes the last variant and checks that the original can open beside a variant.

The dedicated IPE 120 profile check passed. The initial storage test treated all catalogue entries as structural member inputs. The revised Windows test passes with 64 member materials and four seal compounds (EPDM-70, FKM-75, NBR-70 and TPU-93). It checks the mass densities and rejects the four compounds as member inputs because they lack elastic properties. The library and solver are unchanged.

Linux, physical mouse input, arbitrary profile rolls, circular frame members, detailed weld preparation, and automatic detection of matching drilled solids were outside these checks.
