# Preparing an occurrence transform once per scene

Status: accepted as a small measured scene-preparation improvement. It does not
solve the remaining minute-long native Assembly loading time.

`ComponentTransform` evaluates the six Euler trigonometric values once per
occurrence in `build_scene()`. Every point/direction retains the original X, Y, Z
arithmetic and translation order, including signed-zero behavior. There is no
persistent cache, reference-solving change, native-format change or approximation.

The independent scalar-equation matrix covers 24 direct/nested poses, cardinal
and non-cardinal rotations, positive/negative translation, display and reference
vertices, edges, points, axes, constraint markers and dimensions. It compares
binary64 bits and source identity, and verifies that the immutable source is
unchanged. An initial direction test exposed a signed-zero difference; the
retained implementation uses the original final zero addition and passes the
matrix (`prepared-transform-equations.log`, subsequently included in the passing
`scene-validation-native-checks.log`). The earlier failing run is not accepted
evidence. The latest actual Assembly command-scene, reference-tools, history and
refresh-scope GUI checks also pass as recorded in the existing Properties audit.

## Current-code controlled measurements

The private scalar build replaces only the 27 `build_scene()` point/direction
calls with the original per-value preparation. Both binaries otherwise contain
the accepted current code. The comparison is serial on Windows Release, using
the private ZE0064 Assembly and a warm OS file cache.

- Five scene builds per variant return the same complete geometry/identity
  digest `16531216653130804975`, with 1,289,386 vertices, 1,228,282 triangles
  and zero Body calculations. Scene medians are **2,315.79 -> 2,084.86 ms**
  (10.0% reduction). The first individual scene pair is slower in the candidate
  (2,409.93 -> 2,470.34 ms); the four later candidate samples are faster.
- Four complete GUI opens A0/B0/A1/B1 measure actual first-frame presentation.
  Pairs are **63,486.5 -> 60,987.9 ms** and **61,129.5 -> 61,037.7 ms**.
  The median is **62,308.0 -> 61,012.8 ms**, a 2.08% reduction. The second
  pair's small difference shows why this is not a large whole-load speedup.
  All runs finish successfully with identical displayed/reference packet counts.

Evidence: `build/component-transform-current-comparison.json`,
`component-transform-native-{scalar,current}.*`, and
`component-transform-current-{a0,b0,a1,b1}-loading.*`.
Scalar application SHA-256:
`4E3E4CF3F3F9FA553707C58A81CDAF123864BD030E49B1CBC95FE6D630E6E397`.
Prepared application SHA-256:
`4546AF25A07FE95D973305A8E187353A9854017E62AB47200B50565EC374A02B`.
Do not treat older, noisier loading samples as additional percentage gains.

Localization review: no user-visible strings changed. Linux and the final
packaged Windows runtime remain unverified.
