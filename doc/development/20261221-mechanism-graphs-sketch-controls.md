# Mechanism playback graphs and Sketch controls

## Player

The player is the last result command in Mechanisms and solid FEM. In member FEM, only Back to model follows it. In Mechanisms, opening Graphs pauses playback. The quantity selects angular, sliding or point channels. Select a channel and use Add curve or Remove curve to compare up to three signals of the same quantity. Dragging in the plot seeks the same player as the timeline.

A joint reports travel relative to its parent. A part reports rotation relative to the Assembly, with signs along the root axis for a spatial chain of parallel revolute joints. The angle stays unwrapped. A general spatial chain has no single part angle and retains its joint and point channels. Points use the Assembly frame and include moving origins and supported attached construction points.

The first open for a motion source samples 501 equally spaced instants using the prepared solver. The player restores the paused pose and reuses the data until the source changes. The graph selection lasts for this player session. Angles and slide travel start at zero. Time is simulation time, independent of the playback speed multiplier. Cursor values interpolate adjacent samples. Speeds and accelerations use five-point derivatives with one-sided stencils at the ends. Path length integrates speed using trapezoids. Fast oscillations, starts, stops and short program segments can be under-resolved. Graphs are inspection aids. They do not determine CAD geometry.

## Equation library

The existing equation dialog and live preview are shared by Sketch and DXF. Templates cover a Wankel housing, circle involute, Archimedean spiral, cycloid, sine wave, ellipse, radial cam, hypotrochoid, catenary, superellipse, bell nozzle wall, parabolic mirror and aspheric lens surface. These are geometry examples. The bell wall is a schematic open meridian. The optical examples describe a single surface profile each. No fluid or optical performance is calculated.

Load and Save exchange UTF-8 text with LF or CRLF line endings. An example file follows.

```text
x(t) = t^2/(4*focal)
y(t) = t
t0 = -diameter/2
t1 = diameter/2
[parameters]
diameter = 100
focal = 45
```

Loading validates the structure and fits the candidate before replacing the draft. Saving uses an atomic file write and leaves the dialog open. Only OK submits a curve. The document retains its existing equation, topology and persistence contracts. The text file is independent of the document.

## Windows verification

| Area | Evidence |
| --- | --- |
| Geared Wankel | Both native examples passed. The geared GUI fixture checked 501 positions against 1080° shaft and 360° rotor motion, both angular speeds, zero angular acceleration, rotor centre speed, centripetal acceleration and a 90π mm path. Adding and removing a curve, forward and reverse chart dragging, the slider, unchanged pose on open, theme changes and video export passed. Graph open and paint measured 12 ms in the final local Czech run. |
| Program and FEM | A slider program retained its paused midpoint and rewind branch. The joint moved 4 mm and an attached point moved from X = 17 to X = 21 mm. The leaf axle, member FEM and solid FEM GUI runs passed, including the player order checks. |
| Equation files | All 13 examples fitted and survived text round trips. Truncated input left the draft intact. Tests checked open or closed topology, catenary height, superellipse identity, the bell profile endpoints and single throat, parabolic focus and aspheric sag. Invalid input and Cancel left the Sketch unchanged. |
| View gestures | Mouse events on both purple grips checked cursor tracking and a stationary fit point. A click preserved automatic mode. Numeric entry, automatic reset, OK and Cancel passed. Framebuffer checks covered orange poles, polygon visibility on curve and point selection, editing and deselection. The separate workspace test verified closure, shared endpoints, self-tangency and persistence for both spline types. |
| Native Sketch matrix | Open and closed curves, repeated handle edits, fixed points, both point orders, distance and signed X/Y dimensions, driving and reference modes, applicable locks, rejection of locked references, repeated value changes and drags, identity, Undo/Redo and native reopen passed. Separate suites covered external midpoints, contour dragging, trim fragments and contacts, DXF spline import, closed extrusion, planar treatments and sweep. |
| Localization and appearance | All seven catalogs had matching keys and placeholders in the changed dialogs. The translation contract, localized library controls and Wankel playback ran in Czech, English, German, French, Russian, Italian and Polish. The graph and control polygon were checked with live light, dark and light changes. |

The focused grip test uses a native Sketch in a front view. External tangent contacts on both sides, dependent trim after a grip drag, very large sketches and oblique nested Assembly editing were not exercised as combined cases. System file picker interactions and the full DXF editor workflow were not automated. Linux was not built or run. The framebuffer test requires a display-backed Qt platform and uses Xvfb on Linux when available.
