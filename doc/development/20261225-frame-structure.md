# Frame structure in an Assembly

## First implementation

Use **Frame structure** in a saved Assembly. A new frame starts with one empty Sketch reference. Click a line in the model View to add its whole Sketch. Each pick leaves a new arrow row ready. Up to four rows are visible, with scrolling for additional references. A short middle click ends entry. Click a filled field to replace its Sketch, use the eye for inspection, or use the red cross to remove that row from the selection. Cancel discards the pending edits.

The sources are Sketches of the active Assembly and independent Sketches in its Skeleton occurrences. Ordinary Parts and private material profiles are excluded. The label includes the source file. Selecting both Assembly and Skeleton Sketches shows a notice. All selected segments must share one plane after applying the Body and occurrence transforms. Source geometry remains read-only. Local keys retain the Assembly Sketch ID. Skeleton keys also identify the occurrence path and source document, so moving a component preserves the binding and replacing the source cannot silently reassign it.

Each authored straight segment supplies exactly one position. Split the Sketch to terminate a member. Intersections between two continuous segments do not split either. For a cross, draw one continuous segment and two incoming branches. The command does not edit Sketch connectivity.

The planar solver supports the factory EN 10219-2 SHS and RHS files, a quarter turn, independent axial corrections, mitres, angled tees and crosses. A weld gap is measured perpendicular to the joint. Entering the total for a mitre splits it equally between the two profiles. Editing one profile keeps the other end in place and updates the total. An incoming branch at a tee or cross takes the entire gap. Zero is the default. The wire shows the nominal outer envelope. The Part calculation uses the stock's actual rounded section and wall. Manual cases require a change to the input before calculation.

The overview provides the common section and orientation. **Assign to all** changes those settings and preserves existing end corrections. In the plan, click a line for its two axial corrections, a number for the individual profile or a point for the joint. The three groups in the dialog Tree lead to the same editors. The detail and overall plan share solved outlines. **Back to overview** and clicking empty plan space both clear the object selection. The generated occurrences appear under their frame in the Assembly Tree until dissolution. Their native owner, paths and source Sketches stay unchanged.

Mitre fields identify the profiles by their current position numbers. For end slope `s`, moving the cut by `d` along its normal changes its axial reach by `d * hypot(1, s)`. The existing gap stores the symmetric offset. The two existing axial corrections encode the difference from an equal split. The fields read the resulting normal distances, including any direct end corrections. An extension across the nominal cut plane can therefore show a negative contribution. Perpendicular distances were checked on the actual outline corners with both member directions, equal and unequal widths, and four joint angles. No native format change was needed.

**Find matches** proposes sharing identical nominal frame members, allowing end reversal and a proper rotation. **Use matches** replaces the assignments with this proposal. **Independent** breaks a pair. This comparison only covers pristine section and end definitions. A changed external member file or a dirty open member prevents replacing it. Dissolve the frame to continue with independently modified Parts.

OK writes new Parts in a fresh directory beside the Assembly and commits the frame and occurrences together. Save the Assembly to retain the edit. Previous generated files remain available for Undo and old saved Assemblies. A new frame requires a saved Assembly. No directory is needed for preview. Opening Properties reads the current Sketches by persistent identities. An unchanged OK skips solid calculation. To update after changing a Sketch, open the frame Properties and confirm. Missing geometry blocks the update and retains the old members. Restore the source or deselect its Sketch to release its members as ordinary occurrences. Dissolution leaves the Parts, their cut planes and placements intact.

Assembly 65/79 stores frame definitions and native component references. Earlier Assemblies open with an empty frame list. Straight ends use the two existing extrusion distances. Angled cuts use two local datum planes and ordinary Up To limits. The blank parameter for a mitred member is the maximum axial extent of the nominal stock envelope at generation time. Recalculate this length separately after manually changing the planes of a dissolved frame.

## Windows verification of Sketch selection

The Assembly GUI test selects lines in the 3D View, checks replacement, duplicate suppression, independent inspection, short middle click, removal and Cancel, and restores the ordinary picker. It checks the arrow row and dialog height through five rows, then removes all references. A rotated Skeleton supplies a 400 mm member with endpoints at (35, 20, 0) and (35, 420, 0) mm. A normal Part with the same Sketch name and geometry is ineligible. A mixed layout shows the notice and keeps both sources distinct. The suite also checks native round trip, Undo/Redo, unchanged OK and all seven language catalogs.

On an isolated copy of a working Skeleton layout, picking one of the six Sketch segments selected the entire planar network of six members and eight nodes. Four vertical point extrusion curves remained outside the selection. Preview produced zero Body calculations. The first pick grew the dialog from 730 to 764 logical pixels in height. Removing that row restored 730 pixels. Confirming the selection created six positions. Linux and large nested assemblies were not exercised in this check.

## Further design

The following design includes future extensions beyond the current planar subset. Arcs, arbitrary roll, flange copes, automatic bevels, comparisons of drilled solids and automatic updates on Assembly Regenerate remain open.

## Two views of the same frame

1. **Řešič uzlů** defines the independent member required at each position. Start with one or more Sketches, assign sections and solve joints. Every position works without pairing.
2. **Postprocessing** optionally reuses one finished Part at several positions. Each row has a position, a Part, a local orientation and a match state. For example, `01 – Profil01`, `02 – Profil01`, `03 – Profil03` put three occurrences in the Tree. The first two share one Part. Their BOM quantity is two if their purchasing properties agree. The user can switch views without recalculation.

The underlying requirement at 02 stays independent of 01. A change to a joint may invalidate the match. Recheck affected pairs after an explicit edit or regeneration. Mark just the affected rows, show why they differ and retain their last valid placement. Preserve both the independent solution and the user's pairing decision for repair. Never overwrite the master or silently drop a new cut. Exclude an unresolved match from confirmed production output until repaired. **Unpair** restores the latest independent 02 definition at its original placement. 01 and its other occurrences remain intact. Pairing has no path back into the node solver.

## Sketches and placement

- Select multiple Sketches in the Tree or View. Build one transient graph of exact lines, circular arcs and nodes. Reuse the truss workspace's source mapping and profile lookup where applicable. Keep source identity, direction, parameter interval and end identity. Preserve through-members at branching nodes. Projected crossings alone create no connection. Disambiguate real intersections and coincident endpoints within explicit model tolerances.
- Select all members, a subset or an individual segment or arc. Assign different sections from Engineering Tables or another eligible Part. Keep section, insertion point and angular adjustment separately editable. Use a lightweight wire preview.
- Put the section origin at the midpoint by arc length. For a circular arc use half the signed sweep, including major arcs. The section normal follows the oriented tangent. In the proposed default use Assembly XY as the reference. Project its +Z normal into the section plane and use +Y when parallel. Retain the chosen orientation through edits, including near-vertical members. Apply a signed roll about the tangent, with shortcuts for ±90° and 180° and numerical entry such as 37.5°. Preserve handedness. Respect each source's authored local section frame.
- For a straight member start at the middle Sketch, extend each side to its node and use independent signed end corrections. In the factory length mode the total is `L = dA + dB`, where both symbols are resolved from persisted dimension identities. With a target plane, use the actual evaluated extent. A mitre may require additional stock for its long point. Keep nominal span, overall cut length and purchasing length distinct.
- For a circular member use the existing Revolution axis field. Both branches share the axis through the circle centre perpendicular to the arc plane. Evaluate each angular extent separately. Defer developed lengths and neutral-axis rules. A sum of extrusion distances applies only to straight members.

## Solve the node on the welding table

Select the **node**. Count incident branches, including both directions of a continuous member. Use 2, 3, 4 and more as ways to present the joint. Choose the working plane, participating profiles, ordered operations and roles within the node. First solve the flat subframe, then connect out-of-plane members to its actual faces. An isolated end extension can use an ordinary target and correction.

- A planar mitre shares one cut plane. At a square corner with equal aligned rectangular sections both cuts are 45°. With unequal widths or offsets, intersect the actual projected outer boundaries and the inner boundaries. The two intersections define a candidate cut line. Check both resulting solids, interference and remaining contact. Degenerate or parallel boundaries require another solution.
- An angled T can be offset to either side. Keep the through-member continuous and trim the incoming member to the selected face. In a three-member corner, mitre A and B first, then bring C to their underside at the required angle. Avoid an automatic three-way pointed end.
- For channels, tees, IPE, HEA, HEB, HEM and mixed sections, consider webs, flanges and root radii. Offer explicit copes where required and preview actual material removal. A bounding rectangle alone cannot validate a joint.
- For a typical square hollow section mitre, use face contact by default. Optional weld preparation can specify a gap normal to the mating plane and independent bevels on selected walls, with angle and remaining land. Keep these separate from axial extension and the mitre angle. Show the resulting total clearance. These are geometry controls. Fabrication requirements come from the applicable procedure.
- Defer automated bolted connections, hardware and specialised slotted-extrusion placement.

## Local history and dissolution

Drive end trims from **read-only external references to the controlling Sketch geometry**. Each reference identifies the source Sketch, line or arc, oriented end and node. Derive the cutting plane from the authored point and tangent, the selected side, section dimensions and offsets. Adjacent Parts can read the same layout without referencing each other's finished cuts. Validate the dependency direction before committing. If a link back to the owning Assembly would form a cycle, use a shared upstream native layout or an explicitly evaluated local definition. Keep the last valid frame for repair if the source disappears.

The owning Assembly positions its immediate occurrences. Each Part owns its section, two extents and ordinary local manufacturing features. Anchor each end's cuts, chamfers and other operations to **that end** using stable local references. Moving one end carries its features with it while leaving the opposite end alone. Preserve later user features. Activation allows drilling an independent leg without affecting its neighbours.

**Rozložit** removes the live node solution and its driving links. Leave Parts, positions, orientation, finished cuts, local end references, manually added holes and deliberately shared occurrences in place. Resolve each generated external driver to an ordinary editable local Sketch or feature definition before detaching it. Preserve unrelated user-authored external references and the source Sketches. Check equivalence of geometry, placement and BOM before committing. A failure leaves the frame intact. Reject unresolved pairs before dissolution. Verify Undo, Redo and save/reopen with no required auxiliary files.

## Pairing and reuse

Every new member starts as its own editable Part. Keep a stable position ID separate from its displayed order and filename. Use Tree order to offer an earlier master and let the user explicitly assign a target to it. Store the identity of the master, so reordering alone cannot redirect a pair. The target uses a real occurrence of the chosen Part, with its own placement and optional rotation or end reversal by a proper rigid transform. A mirror is a different case. Resolve shared references to a single master and prevent cycles.

Check the complete transformed solid, end treatments, hole locations, material, finish and other production properties before accepting a match. Show differences in the preview and allow reorientation or unpairing. Keep independent edits recoverable. Editing a shared Part affects every occurrence. To drill only 02, unpair it first. Do not delete the previous file as a side effect of pairing.

Acceptance example: four legs placed by a circular pattern may share one Part if their holes and cuts match after rotation. After changing one node, flag the affected position. Unpair it to obtain a quantity of three plus one. Dissolve, extend one end of the unique leg and verify that its cut follows, its opposite end stays fixed and the other legs remain unchanged.

## Implementation boundaries

Review `cpp/app/wire_fem_workspace.cpp`, `cpp/app/wire_fem_profiles.inc`, `cpp/modules/workspace/src/sketch_truss_sources.cpp` and `zima/document/member_profile.hpp`. Use the shared placement contract without modifying its solver. Apply the [feature performance guide](../FEATURE_PERFORMANCE_GUIDE.md). Keep preview, explicit calculation and acceptance separate. Cache only unchanged inputs. Check actual native geometry, identities, Undo, Redo, reopening and regeneration after source loss and repair. Measure interactive and commit costs separately. Navigation between tabs must not trigger regeneration.
