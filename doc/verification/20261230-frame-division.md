# Assembly frame stock lengths

The Windows Release checks on 2026-12-30 used OCCT 8.0.2 and project-local temporary files. No user assembly or catalogue file was converted. The protected production project's historical backup still matches all ten recorded sizes and SHA-256 digests. The original project directory was absent at the time of this check.

## Operation

In Frame structure choose **Stock division** in the overview. **No division** keeps the original one-position-per-entity behavior. **Equal lengths** divides the blank by the smallest feasible number of pieces. **Full lengths and remainder** uses the maximum first, reserving enough stock for a valid final piece when a minimum applies. For 13,200 mm and a 6,000 mm maximum the results are 3 × 4,400 mm and 6,000 + 6,000 + 1,200 mm. Division affects the frame. Pipe routing retains its separate controls.

Limits come from the selected profile, including the active tube Family row. The Length input's range constrains stock. Its ordering step does not round cut locations. An unconstrained profile has no implicit six-metre limit. The draft marks internal stations and shows counts. Only confirmation creates Parts. A change to a source sketch is evaluated during explicit regeneration.

The solver first computes the complete joints of the authored frame. It keeps both outside end definitions and creates square internal cuts on lines or radial cuts on circular arcs. Circular stations use exact signed rotation around the bend centre. Mitres use the developed blank envelope on the centre radius. The axis, height shift and section roll come from the solved member. Display tessellation does not define the arc. A piece too short to contain its end cut can fail the normal modeling confirmation. No allowance for saw kerf or automatic splice hardware is included.

## Persistence and ownership

Assembly header 71 and payload 85 store an optional division definition. The source rows retain the sketch, segment, point IDs and editable joint settings. The first occurrence retains the design ID, subsequent pieces have their own occurrence IDs and stable segment keys local to the same run. The ordinary frame positions and component list contain actual manufactured members. Regeneration reuses surviving occurrence IDs and removes surplus frame-owned positions only after dependency checks. Deselected sketches still release independent Parts. The source rows, not generated internal stations, feed the next joint solution.

Payloads through 84 convert to no division and reject a backdated division record. Opening never rewrites older documents. Save and Save As write the new version. Both regenerated Assembly start templates were compared with the previous templates. Only the outer and inner version fields changed. Part and Drawing formats, stored catalogue Parts and shared container placement are unchanged.


## Windows Release verification

- The layout test checks both distributions at 13,200 mm, a different 4,800 mm limit, signed sweeps of ±1.7 and ±4.9 radians at 4,000 mm radius, both endpoints, midpoint tangents, lengths and continuity. In 24 curved joint configurations it compares both physical mitre corners with their unsplit locations.
- The native Part test creates a rectangular hollow section from an actual catalogue source. The straight run takes lengths 13,200, 13,200, 6,750.5, 6,000 and 12,000 mm next to a 10,000 mm clockwise arc. It checks occurrence identities, grounded placements, endpoints, angles, individual Part lengths, unchanged source stamp and the reopened BOM sum of quantity times length. Shortening a run with a dependent placement failed before any Part creation. Unchanged regeneration made zero additional body calculations and created no files.
- The Assembly storage, Assembly contract, metadata, Frame layout, Point profile, pin library, Family and OCCT Gauss interval tests passed. Storage checks include backdated division rejection and historical conversion. The full Point profile test took 93.23 s. The dedicated division sequence took 2.385 s. These are elapsed observations on one machine.
- The new UI test starts from an Assembly sketch with a straight member and a semicircle, assigns stock and creates five occurrences. It changes distribution, tests Cancel and unchanged OK with no session generation change, checks saved data after a fresh load, disables division, exercises two Undo operations and one Redo. It passed in 7.82 s including application startup.
- Frame layout, frame copies, routing, component Properties, placement controls, translations and metric startup checks passed. The first run of the two older Frame GUI checks expected the retired one-piece hint. They passed after updating their assertions to cover the new hint and all three choices in cs, en, de, fr, ru, it and pl. Catalogue checks covered 6,256 Qt entries and 991 named keys per language. The imperial new-document case exceeded the initial CTest limit of 120 s. The same startup check passed independently in 103.00 s with a separate verification workspace and Chromium GPU compositing disabled.
- The development launcher `zima-cad.bat` passed the File Manager variant insertion check. All 29 observed OCCT modules reported 8.0.2 and the same Release directory supplied Gmsh.

The matrix does not cover every combination of section, copy orientation, cut and external reference, or arbitrary production projects. No native Linux or Debug build, signed distribution or full regression run was performed for this change.
