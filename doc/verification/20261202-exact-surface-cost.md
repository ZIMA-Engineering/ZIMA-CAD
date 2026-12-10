# Exact surface evaluation and attachment cost

## Cause and change

The new Worm Point matrix exposed excessive exact-reference evaluation cost.
An actual persisted worm surface has degrees 3 and 17 and an 18 x 18 control net.
The former tensor de Boor implementation repeated the same basis arithmetic and
allocated temporary Taylor coefficient vectors for every control row.

The shared C++ evaluator now computes each univariate Taylor basis once per
parameter, then contracts the local homogeneous control net. Anchoring homogeneous
coordinates at one pole reduces translation cancellation using partition of unity.
Small coefficient arrays use inline storage; arbitrary higher orders retain a
dynamic fallback. The exact contact solver rejects a duplicate accepted solution
before repeating the identical trim-domain check. Candidate order, first accepted
identity, tolerances, search budgets, offset sides and supported surface kinds are
unchanged. No tessellated reference, new cache or platform-specific algorithm is
introduced. There are no new UI strings or persistence fields.

## Independent checks

The previous evaluator was compiled beside the changed evaluator in one Release
executable. The reference source SHA-256 is
`518EAFD9CAC2F07D96F178D012F21FCFEB47A9656A0DA42E768DA542C1EA5772`.
Only its public function names and duplicate type-validation definitions were
adjusted to permit linking. A matrix compared 6,336 values, derivatives and normals
covering all eight surface kinds, both normal sides, reflection, 0--3 nested
offsets and twelve actual worm surfaces. Maximum absolute difference was
5.85221e-12; maximum scaled difference was 4.21077e-12 against a 5e-11 budget.
This is numerical equivalence within that explicit budget, not bitwise equality.

An independent polynomial oracle checks
`z(u,v) = u^2 + 2*v^3 + 0.3*u*v`, including first/second derivatives and normals,
on tensor Bernstein surfaces of degrees (2,3,7,17) x (3,7,17,25). Twenty-five
parameter locations include both ends. Offset checks use independent finite
differences. Existing nested-offset cases also exercise coefficient orders beyond
inline capacity. The exact-surface, capture and placement suites passed together
in 3.92 s (`build/verification/gears/exact-surface-basis-regression.log`).

The complete native tooth Point matrices passed original and patterned edges/
faces, three successive module changes, exact contact, Undo/Redo, cached native
reopening and cold regeneration. Families: spur 16.50 s, helical 45.87 s, internal
56.14 s, bevel 19.48 s, worm 17.08 s and wheel 335.68 s. The worm has one full-profile
operation and no tooth Pattern. Logs are `tooth-point-basis-0.log` through
`tooth-point-basis-3.log`, `worm-tooth-point-basis.log` and `wheel-tooth-point.log`
under `build/verification/gears/`.

## Timing limits

Four paired in-process samples of 4,000 evaluations measured:

| Surface | Previous evaluator | Changed evaluator |
| --- | ---: | ---: |
| Rational cubic fixture | 173.8--177.1 ms | 17.8--20.0 ms |
| Actual degree 3 x 17 worm surface | 1,226.7--1,246.8 ms | 32.6--34.4 ms |

The complete Worm Point matrix previously took approximately 714 seconds from
process/log timestamps; the final unchanged operation matrix took 17.0775 seconds
with a stopwatch. Intermediate allocation/deduplication changes alone took
374.366 seconds. These runs used the same Windows MSVC Release configuration but
the workstation also had other development activity. They establish the observed
cost of this fixture, not a general application or large-Assembly speedup.

The native geometry/reference equations were checked on Windows. Linux execution,
final packaged runtime validation and any large-Assembly benchmark remain separate
work. The user's approximately 150 MB Pro/ENGINEER machine has not been measured
as part of this change.
