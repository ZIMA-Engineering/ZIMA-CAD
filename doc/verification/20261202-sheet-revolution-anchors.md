# Sheet Revolution attachment anchors — 2026-12-02

## Scope and cause

Switching an attached Sheet Revolution between an edge endpoint and its midpoint
must keep the authored profile and rotation axis in the same world positions.
The initial regression failed when switching back from the midpoint: the profile
offset dimensions were restored but the axis points retained midpoint coordinates.

The feature-specific resolver now rebases the owned Sketch for an anchor change
on the same, unchanged exact sheet boundary. It retains endpoint reference caches
at the midpoint, preserves asymmetric profile corrections, and binds authored
origin-point dimensions to their original physical source point. Body-local
calculation carriers retain the containing Part identity for these references.
The shared placement solver is unchanged. No native schema fields were added.

The Properties consumer also preserves the attached profile's XY plane instead
of applying the generic FRONT/XZ profile rule, and normalizes temporary Body
carrier reference ownership back to the real Part. Both mismatches previously
made unchanged OK look like an authored edit. Preparation uses the actual input
sheet boundary packet, including the exact midpoint, as the Bend command does.

## Native checks

`zima_cpp_sheet_revolution_anchor_tests` exercises 12 native Flat boundaries of a
generated Flat–Bend–Flat fixture. It covers:

- Starting at either endpoint or the midpoint.
- Parallel and slanted rotation axes, both axis directions and both point-pair
  dimension selection orders.
- Free axes, unlocked origin X/Y drivers, profile-point X/Y drivers, locked
  origin X/Y drivers and reference X/Y dimensions.
- Original and asymmetrically corrected profile endpoints.
- Six successive anchor switches per combination, point dragging, numeric
  dimension editing and native serialization/reopening after every switch.

The independent coordinate equations and world positions use a `1e-7 mm`
tolerance. Unlocked drivers follow intentional dragging; locked drivers reject
dragging without changing the Sketch. Intentional numeric edits remain possible
for locked drivers. Reference dimensions measure without driving geometry.
External support definitions remain unchanged during dragging and dimension edits.

Result: **8,640 anchor/edit/reopen checks and 12 source-dimension changes passed
in 18.03 seconds** on Windows. Log: `build/sheet-revolution-source-edits.log`.
The source checks change a real native Flat from 30 x 12 mm through 37 x 12,
37 x 19, 26 x 9 and back to 30 x 12 mm for all three initial anchors. They edit
the native Sketch point coordinates, explicitly regenerate, and independently
check the new exact boundary anchor and world movement of the rotation axis.
This verifies that anchor rebasing does not freeze geometry after a genuine
source change. Native save/reopen, cold calculation and Undo/Redo also pass.

## GUI and dependent operations

The GUI regression passed in **5.82 seconds**. It exercises the real creation
dialog, mouse clicks on endpoint/midpoint buttons, repeated entry into the owned
Sketch, world point identities, OK/Cancel, Undo/Redo and native reopening.
Unchanged OK is checked at the retained midpoint and a changed endpoint, and
after reopening: no kernel calculation and no document revision change.
Initial edge entry uses the dialog API; this test does not claim mouse picking
coverage for that entry.

`build/sheet-revolution-final-gates.log` records five passing gates in 121.09 s:
the new GUI check, the 8,640-case native matrix, the general Bend attachment GUI
matrix (73.33 s), native Profile commands (4.83 s), and all five translation
catalogs/UI languages (21.00 s). Earlier affected Bend-side, Flat-command and
Sheet-state/cone native gates passed in 44.45 s; see
`build/sheet-revolution-anchors-neighbor-gates.log`.

## Limits and remaining work

This is not exhaustive Sketcher coverage. Direct coordinate-axis dimensions,
point-to-line dimensions, symmetric dimensions, arbitrary auxiliary curves and
trimmed external supports are not covered by the native matrix above. Source
removal/replacement, rotated owning Bodies and Assembly occurrences require
further checks. GUI dimension-value edits and mouse
dragging are not yet covered by the new GUI regression.

Separate axis and end-profile Sketches, two-sided/symmetric profile variants and
corner blends are separate unfinished Sheet Revolution extensions. This result
does not claim their implementation or developability verification.

Linux and packaged Windows runtime verification remain pending. Localization
review: this resolver fix and its tests add no user-visible strings; the anchor
controls use the existing shared localized labels.
