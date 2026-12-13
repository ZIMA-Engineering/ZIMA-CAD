# Chamfer on separate rounded rims

## Scope

The equal-distance ZIMA chamfer previously tried to recognize a single
continuous path across the entire selection. With two separate rounded
rims, the individual-edge fallback treated a corner arc as a complete
circle. The same defect was reproduced in a synthetic regression and a
local Part before the fix.

The kernel now groups connected edges by shared topological vertices when
the whole selection cannot form one route. Each separate rounded contour
uses the existing route builder. Its selection indices are translated back
to the original order before resolving terminals and applying the tools.
The Boolean stage, material classification, face history, final validity
checks and asymmetric single-route contract are unchanged. This change
adds no UI text, localization keys, settings or document fields.

## Windows verification

The synthetic test interleaves the top and bottom edges of a rounded
plate and checks exact input edge identity, tool sharing within each rim,
face ownership across rims, validity and removed volume. For two equal
chamfers of size `d` on a simple rounded outline of perimeter `P`, the
expected removal is `P*d² - 2*pi*d³/3` while the offsets stay regular and
the two cuts are separate.

A private test copy with two 16-edge contours retained all input references.
The two cuts at 1 mm removed 367.604716763 mm³, within 0.000001 mm³ of the
analytical result. The upper and lower routes each removed half that volume
when selected separately. Reversing the route order preserved the volume.
The test also covered creation, regeneration, changing the distance to
0.7 mm and back, Undo/Redo, native save and reopen. A duplicated route,
disconnected asymmetric input and a partial arc without its adjacent
segments were rejected without changing the prior definition or revision.

The GUI verifier opened the isolated copy, regenerated it, checked both
preview groups and all 32 node labels, and cancelled Properties. Published
wire samples matched the expected preview. No original project files were
changed.

The Release build passed all six native suites for direct batch edge
treatments, support selection, planar fillets and chamfers, commands and
queries. The isolated GUI check also passed from the executable selected
by the normal development launcher.

## Timing and limits

Windows x64 Release, same workstation and local input, baseline
`368fbe68f`. The two baseline attempts failed after 565 and 559 ms. A
failed attempt is not a successful-operation timing baseline. After the
fix, the first successful explicit regeneration took 4,515 ms, then 19
and 22 ms with unchanged input. Creation after deleting the failed
feature took 3,530 ms. An unchanged command took 1.6 ms and reported no
change or revision increment. These are CLI wall times, excluding startup
and file opening. The independent single-rim checks completed in 1.93
and 2.15 seconds. Concurrent release checks made the timings noisy.

Linux verification remains pending. The fix is subsequent to Windows
build 2026121303.
