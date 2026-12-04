# Exact analytic planes for profile targets

## Cause and scope

`document::resolve_profile_target()` recognized an analytic plane but recovered
its origin and normal from the first nondegenerate display triangle. That could
make an exact Up To plane depend on tessellation precision or reject it when its
display triangles were degenerate. The shared resolver now uses the persisted
analytic plane frame, normalizes its axis and preserves its authored reversal.

The existing triangle index and finite-coordinate checks remain. Multiple
analytic supports carrying the same reference must agree within 1e-10 angular
cross-product tolerance and 1e-8 mm plane offset. Conflicting supports are
rejected. Curved/unknown supports retain the existing face behavior, and native
datum packets without analytic metadata retain their established path.

This changes target resolution, not container placement, native storage,
templates or factory assets. It introduces no user-visible strings; existing
localized validation messages are reused. It does not by itself implement
one-time limits from ordinary external Parts.

## Windows verification

Twelve analytic-plane cases cover three orientations, both reference directions
and both axial sides. Display geometry is deliberately shifted and nearly
degenerate. Tests independently verify the authored plane and signed ray
distance to 1e-12 mm and reject conflicting supports sharing one identity.
Existing coarse curved-face classification remains tested.

All six native suites passed in `build/analytic-target-plane-tests.log`:

- External Skeleton profile targets, including source changes and persistence.
- Extrusion limit contracts, including the new analytic-plane cases.
- Hole target commands.
- Opening target commands.
- Ordered multi-target native Feature limits.
- Feature draft behavior.

These are correctness checks, not a measured performance claim. The combined
test run took 103.33 seconds. This checkpoint has not verified the change on
Linux. GUI target regression is being included with the subsequent Skeleton
point-target checks.
