# Loft owned-profile visibility after Sketcher

## Defect and change

Returning from a Loft-owned Sketch to its child Properties displayed the native
points and work plane, but hid the profile curves in Shaded mode. Confirming the
child restored those curves in the parent Loft Properties. The private command
scene still contained the curves: their `loft:input:` identities did not enter
the ordinary Sketch stroke pass, and the child cleared the transient wire.

The child now publishes the existing authored Loft wire through the same
transient channel as its parent. The identical native edges remain in the
command scene for picking, marked as overlays to avoid a second base-wire pass.
The existing Body and occurrence transforms remain authoritative. No geometry
calculation, shared placement solving, Sketch constraint behavior, native
format or user-visible text is changed by this fix.

## Windows verification

The native GUI harness runs on a private Windows desktop without sending input
to the user's application or writing its documents. The initial corrected run
`loft-return-1209` passed in 33.712 seconds. The final strengthened regression
`loft-return-1209-final` passed in 33.299 seconds, including native/transient
identity checks for both circular profiles and straight guides and zero body
calculations throughout return, offset edits and display-mode changes. Its screenshot
`build/verification/loft-return-1209/work/loft-owned-profile-return.png` was also
visually inspected: all three circular profiles and their guides remain visible
while the owned Sketch Properties is open.

| Check | Evidence |
| --- | --- |
| Return from ordinary Sketcher before child OK | Matching native/transient references and coordinates; cyan pixels at projected curve positions |
| Plane offset 0 → 103 → 0 mm | Wire remains present and rendered after each edit |
| Wire, Shaded with edges, Shaded | Same authored curves remain visible |
| Cancel and private parent draft | Existing GUI assertions retain the previous definition and document state |
| XY/XZ/YZ planes, plane/face entry and parent-local placement | Existing GUI suite passed |
| Selection, inspection, profile ordering and reference dimensions | Existing GUI suite passed |
| Native save/reopen and Undo/Redo | Existing GUI suite passed |
| Localization | Five-language GUI checks passed; 6,035 catalogue keys and 5,568 source translation calls validated |

The regression concerns presentation at the Sketcher/Properties boundary. It
does not change or establish exhaustive coverage of the Sketch dimension solver
or dragging matrix. A nested Assembly occurrence with a nonidentity Body frame
has not yet been exercised for this change. Linux has not been run on this host.
This is development verification, not a new accepted Windows release.
