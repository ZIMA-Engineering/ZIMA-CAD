# General closed contours for H-Curve and H-Sweep

Status: verified and delivered to the normal Windows development launcher.
Candidate u passed all nine native/GUI regression gates and a repeated general-
contour run; candidate v adds the verified profile-input width correction.
No new public release is claimed.

## Scope and mathematical contract

Both H commands accept one closed, unbranched native contour with tangent-continuous
joins, including the seam. The existing selected-circle calculation remains the
analytical path. An empty circle ID selects the general contour from the owned
base Sketch. Construction helpers are excluded. Explicitly stored missing source
IDs remain unresolved; opening Properties must not silently select another circle.
The removed base-circle selector stays absent. Start-point identity remains native.

General winding uses exact rational-curve evaluation, arc-length inversion and
the area centroid, independently of display tessellation. One complete circuit
corresponds to one signed pitch. Radial-guide X scales the contour about its
centroid. Material path approximation is split at native contour joins and knots.
No native schema, start template or protected placement solver changes are needed.

The change also gives ordinary Revolution and Revolved Sheet the shared azure
clockwise/counterclockwise icons and localized direction labels. Reference input
indicator/inspection columns allow the existing fixed-size controls to fit inside
the table grid. Their interaction and deletion semantics are unchanged.

## Defects found during verification

- Rounded-base pipe volume was 6.71699 mm3 instead of approximately 9.54611 mm3.
  OCCT's outer GK integration followed straight trimming pcurves without the
  underlying surface's internal V knots. Analysis now splits only certified
  rectangular spline domains at those native knots. Temporary integration faces
  never enter the Body or reference topology. The corrected value is 9.54604 mm3.
  Existing Body physical-property and Loft tests passed before the final rebuild.
- Mapping a fraction immediately below one into a nonzero spline knot domain can
  round to the upper endpoint. Value and derivative evaluation previously selected
  an out-of-range span. Both now choose the last span from the mapped parameter.
  A shifted-domain linear spline independently verifies points and derivatives
  at both endpoints, adjacent floating-point values and the midpoint.
- Opening a newly created H-Sweep's Properties replayed its preceding material
  once. The existing explicit-calculation output policy now retains H command
  input boundaries. Final GUI checks must verify no calculation and no revision
  change for opening, Cancel and unchanged OK.
- The 30-pixel inspection button exceeded a 30-pixel table column's usable width
  because of the grid. The compact wrapper columns now leave room for that grid.
  All 15 H dialog/language/window-size layout combinations passed on candidates r
  and u. The broader rotation capture also found a 28-pixel indicator column in
  the shared Feature profile input; it now uses the same 34-pixel control space.
  The final width-only correction passed candidate v layout verification.

## Verification matrix

| Area | Coverage | Latest observed result |
| --- | --- | --- |
| Native base edits | 80 dimension states, 240 value changes, 216 center drags; ellipse major/minor radius and rotation; corner radius/diameter; driving/reference and locked/unlocked; three orientations and either ellipse start handle | Passed twice on candidate u |
| Constrained base | Fixed center, locked ellipse axes/rotation; three drag attempts | Rejected without changing the Sketch |
| Native path equations | Ellipse and rounded rectangle; XY/XZ/YZ; both hands; both height signs; three radial-growth values | 72 cases, 6,984 samples passed twice |
| Closed splines | Periodic and interpolating; both hands; 12 successive control-point edits; exact projection, pitch, read-only source and identity | 528 samples and four solids passed twice with the endpoint fix |
| Identity and invalid input | Lost initial point, repair, construction helpers, open/disconnected/sharp/branched contours | Passed twice |
| Solid lifecycle | Both shapes/hands, volume against section area times path length, save/reopen, Undo/Redo | Four solids passed twice |
| Physical translation | Independently reintegrated rigid copy; separately regenerated translated feature; volume, centroid and central inertia | Passed twice |
| Surface and Thin | Open/closed sections, both contours, all three thickness sides; area and volume equations | 16 cases passed twice |
| Actual GUI | H-Curve/H-Sweep on both contours; View point selection, all owned Sketches, successive ellipse mouse drags, OK, save, Cancel, unchanged OK, Undo/Redo | All four command/contour cases passed; open/Cancel/unchanged OK retained revision and calculation counts |
| Localization | Five catalogs and translated dialogs; both revolution command modes and direction values | Candidate u passed all five languages |
| Layout | H, default Feature rotation, ordinary Revolution and Revolved Sheet; five languages/three window sizes in Dark and Czech/three sizes in Light | All 72 cases passed after the profile-field width correction |

Candidate u's complete selected build succeeded in
`build/verification/helical-contour-full-build-1207-u.log`. Sequential results are
in `build/verification/helical-final-1207/results.json`:

| Gate | Seconds | Result |
| --- | ---: | --- |
| General H contour matrix | 26.559 | Passed |
| Existing circular H contracts | 25.566 | Passed |
| Exact curve placement | 1.988 | Passed |
| Noncircular offset/tangency | 15.517 | Passed |
| Boundary surfaces | 29.228 | Passed |
| Body physical properties | 97.215 | Passed |
| Loft | 4.640 | Passed |
| Actual generalized H GUI | 28.536 | Passed |
| Five-language dialogs | 20.778 | Passed |

The repeated general-contour run also passed. It overlapped independent layout
capture and is correctness evidence only, not a timing benchmark. Candidate u's
GUI Properties opening took 115..356 ms and closing 47..109 ms for the listed
small fixtures. These observations are not large-Assembly performance claims.

The separately regenerated sweep is approximated at 0.001 mm and is not an exact
rigid transform of the earlier BRep. Its translation comparisons use one ppm for
volume and tensor scale and 1e-5 mm for the centroid. The independently integrated
rigid copy has stricter bounds: 1e-8 relative volume, 1e-7 mm centroid and 1e-5 mm5
central inertia. This distinction changes test interpretation, not production
calculation precision.

## Limits of this record

Windows is the only executed platform. Linux verification is outstanding.
This is not an exhaustive Sketcher audit. The matrix does not claim new coverage
of every external-support, trimming or contact-side combination, or actual mouse
editing of every closed-spline dimension. The command consumes the existing
Sketcher equations; its owned-contour integration and listed interactions are
the scope here. A pre-existing circular H GUI cap-plane offering failure also
reproduced on the installed baseline and remains separate from this change.

## Local delivery and guide verification

Final GUI/UI build: `build/verification/helical-contour-full-build-1207-v.log`.
Layout results/captures: `build/verification/helical-layout-final-1207/`.
One Light rerun stopped in the unrelated shared missed-Leave interaction prelude
before entering layout checks; its log is retained. The isolated retry passed all
six requested Light rotation cases. No failing layout case was suppressed.

The normal development GUI and CLI were installed with verified recoverable
backups. Receipt: `build/verification/postrelease-helical-native-delivery-20261207/receipt.json`.
The installed GUI repeated all four contour/command interaction cases in 27.788 s;
installed CLI build information passed. Launcher, user settings and both Assembly
templates retained their original hashes. The native format is unchanged.

Fifteen verified native screenshots and their capture metadata update the H,
default rotation and Revolved Sheet guides in all five languages. The public and
offline guide build succeeded, and `python www/check.py` passed 932 HTML pages,
26,957 local references, language coverage and exact runtime/public inventories.
The work is a local development checkpoint; no remote publication was performed.
Protected production documents have not been edited.
