# Native Save: immutable geometry inputs

## Scope and baseline

Continue the Toyota first-Save investigation after the separate Assembly Sketch
Save repair. The representative native input is the private
`build/verification/toyota-step-20261205/G92K1-current.prtz` (355,868,032 bytes).
Its SHA-256 is `70F11F7E02F9A9C352F7DF6F449CFA0523A50E7AEB0439B0303F832E4AF22151`.
User project files are read-only. No format version or persistent contract changes.

The earlier scalar-serializer candidate saved this input in 133.469 s, with
104.314 s in cache traversal and about 20.89 GB peak working set. That is an
earlier observation, not a simultaneous controlled baseline for today's work.

## Rejected encoding-only experiment

A bounded geometry lookup compared all expanded values before reusing a packed
surface or spline. Its independent block-order/byte oracle, collisions, changed
trims, weights, signed zero, UTF-8 and depth checks passed. The entire Toyota
output was byte-identical to the input. It avoided 590,880 compound encodings
(117,796 exact geometry hits), but whole Save still took 182.181 s, traversal
140.971 s, and peak working set 20,887,629,824 bytes. Other stages were also
slower than in the older baseline, so this is not a controlled regression ratio.
It nevertheless did not establish the needed benefit and has been removed.

The experiment still constructed and destroyed the large repeated JSON trees.
Evidence and the removed source are under `geometry-reuse-experiment/` beside
`native-save-geometry-reuse.log`. Do not reintroduce it as a verified speedup.

## Current candidate

Pass immutable exact-surface and large opaque BRep inputs through a Save-local registry. Construct and
pack their JSON on their first occurrence in the existing traversal, then reuse
that encoded value for the same retained immutable object. Temporary handles
must be fully resolved before compression and writing. Ordinary expanded
serialization remains available to other consumers and the byte oracle.

Registration may run in the existing parallel history serialization, but all
registration finishes before encoding. Registry order is not native block order.
Source ownership prevents pointer reuse. Changed objects receive new entries;
no cross-Save mutable or external cache is introduced. Source nesting limits,
reserved-key validation and UTF-8 checks still apply before output is written.
Exact geometry, trims, frames, sides, reference identities and numeric bits stay
unchanged. No modeling evaluation or physical-analysis requirement is removed.

The exact compressed-byte/order oracle, native reopening, ordinary cache, STEP,
transaction and physical-Save checks pass. The new oracle includes retained
surface trims, orientation, signed zero, concurrent history serialization,
one-time source conversion, invalid tokens, depth, reserved keys and UTF-8.
It also verifies that the immutable model inputs remain unchanged. The parity
fixture check initially stopped before loading because it still expected its
pre-conversion definition fingerprint. The approved Surface-from-Body conversion
retains 18 of 20 source faces; the test now expects that converted definition's
fingerprint. Its existing stored area, volume and exact round-trip assertions
remain unchanged and pass. Evidence: `native-deferred-sources-gates.log` and
`native-converted-fixture-gate.log`.

The identity-only registry saved the representative file in **89.655 s**, with
74.920 s cache traversal and **8,919,187,456 bytes** peak working set. Its complete
355,868,032-byte output SHA-256 matches the input. The private runner records
process peak memory through Windows `GetProcessMemoryInfo`; process time includes
load and cleanup, whereas the reported Save is the native operation timer.
Evidence: `native-save-deferred-sources.log` and `.json`.

## Equal immutable sources at the streaming boundary

Loaded surfaces can be equal without sharing their in-memory address. A bounded
geometry sample now selects up to four previously encoded candidates at the
deferred conversion boundary. The **complete expanded JSON** must match before
reuse, including every trim, coordinate, weight, side and signed-zero bit. Hints
never decide equality. Each factory's temporary tree is released immediately;
this does not reintroduce the rejected full-tree encoding experiment. Nested
transient handles remain forbidden. Depth, reserved keys and UTF-8 validation
are checked even when reuse is attempted.

All five native cache/STEP/document/transaction/physical-Save gates pass after
the change, including the independent block-order oracle, deliberately colliding
different trims, deeper equal sources and an already encoded nested handle.
Evidence: `native-deferred-equivalent-v2-gates.log`.

The representative native Save takes **60.532 s**, including **45.693 s** traversal,
4.203 s compression and 0.973 s disk writing. It avoids encoding 85,740 equal
surfaces. Peak working set is **8,916,242,432 bytes**; the complete output remains
byte-identical to the input. The private load/save/cleanup process takes 87.575 s.
Evidence: `native-save-deferred-equivalent.log` and `.json`. This is a useful
reduction, not a claim that one minute is an acceptable final target.

## Changed-geometry GUI verification

The candidate GUI/CLI build and both small drawn-feature/cut GUI gates pass.
The complete private Toyota drawn-cut run also passes, including exact placement
and offset equations, operation/reference persistence, full result equality
after Undo/Redo and native GUI reopening. Evidence is under
`gui-cut-deferred-equivalent/` (log, receipt and final capture). The original
native fixture hash remains unchanged. Candidate GUI SHA-256:
`AB737A35C80D5B498D628F3CF4CDEEFAF73CEF4D3660EFB7ED71BAEB84512739`.

Complete cut OK is 44.398 s: Boolean 5.299 s, result BRep serialization 8.905 s,
edge packets 14.825 s (sampled guides 11.431 s), meshing 2.331 s, face packets
1.998 s. First console Save is **522.327 s**, including **467.352 s** physical
volume integration and **42.269 s** native Save. Full tensor integration runs
alongside volume integration and takes 54.708 s. Subsequent Saves after Undo
and Redo take 7.163 and 8.380 s; they reuse completed physical data. These
results identify the remaining first-Save bottleneck; they do not establish
acceptable overall first-Save performance.

The entire oracle process takes 1154.499 s and peaks at 29,544,001,536 bytes.
That process constructs complete expanded JSON digests and keeps independent
comparison documents alongside the GUI. Its process peak and 85.907 s final
reopen are therefore not standalone product memory/opening measurements.
No competing build or benchmark ran during the sample.

The user separately reported a 24 s FreeCAD Pocket on the large STEP. Its
Sketch, extent, active document and timing boundary have not been independently
matched; record it as a user comparison, not a controlled product benchmark.

During their next ZIMA-CAD trial, the user reported approximately **28 s for
the cut after importing with precision 10**. They explicitly clarified that
28 s is the cut time, not the import time. They also recall NX completing the
operation in a few seconds. Neither observation is an independently matched
benchmark: keep the file, import setting, cut definition and timing boundary
explicit before comparing them with the 44.398 s instrumented run above.
The user considers the observed cut more usable while still expecting further
improvement. They subsequently explicitly allowed builds and benchmarks to resume.

## Unverified follow-ups

### Edge-guide rejection profile

Source review confirms that `form_inward_face_directions` can reject direct UV
evaluation for several distinct reasons before calling the sampled projector.
The current source adds diagnostic counts and lookup/calculation time by the
existing rejection reason under `ZIMA_CPP_CALC_PROFILE`. It distinguishes missing
pcurves, different parameterization, absent/ambiguous/unsupported ownership
orientation, out-of-range parameters, point residuals, and degenerate derivatives.
All rejection predicates, tolerances, equations and resolver choices are retained.
The first large read-only run completes native incremental calculation in
26.865 s. Its 1,094 sampled guides comprise 1,058 point-residual rejections
(7.741 s) and 36 degenerate-normal rejections (0.043 s). These timings do not
include GUI presentation. Evidence: `incremental-guide-reasons.log`.
The subsequent expanded-JSON diagnostic was deliberately stopped after it
reached more than 34 GB working set while hashing the full result; this is not
a completed equivalence gate. The revised optional
`--native-incremental-cache-performance` mode hashes the complete packed native
BodyResult instead, using the separately verified native cache byte/block
contract. It must compare profile-on/off runs of the same binary; its hashes
are intentionally not comparable with the expanded-JSON hashes.

A follow-up profile splits sampled guide cost: edge length 0.034722 s,
projector preparation 0.011506 s, 32,923 projections 5.137967 s, and 18,700 face
classifications 2.868513 s. Caching projector preparation again would not
address the dominant work. Native incremental calculation takes 27.157 s with
profiling and 26.652 s without it, measured serially with the same binary and
private input definitions. This is not a GUI completion measurement.

Both runs complete and their entire packed native boundaries match:

| Boundary | Packed bytes | SHA-256 |
| --- | ---: | --- |
| Original | 138,102,114 | `368f3c0ffae22947c6217f31511e9caea665860c97800f28f3bf803733f4330b` |
| Cut | 298,007,370 | `a303edc70362bda7bffc3a39dd3c84694bad04ef1ee162e1beec0086f7067ce6` |

Evidence: `incremental-packed-profile-on.log` and
`incremental-packed-profile-off.log`. All original calculations remain
unchanged. No new product UI strings are introduced.

### Typed sources and volume integration

A Save-local typed surface comparison now attempts to prove equality before
constructing another JSON tree. It compares all definition fields, preserves
floating-point bits including signed zero, bounds collision candidates and
retains alias ownership. The Windows build now passes, followed by all five
cache/STEP/native-document/transaction/physical-Save gates (21.69 s total).
The new test covers 21 support/generator variants, 1,871 changed serialized
scalar fields and 288 rejected invalid scalar edits, including complete packed
bytes and block order. Evidence: `build-typed-sources-v2.log`,
`native-typed-sources-gates.log`.

The representative native Save now takes **17.574 s**, including 4.788 s document
serialization, 6.133 s cache encoding, 3.145 s compression and 0.631 s disk write.
The complete 355,868,032-byte output is identical to the input (SHA-256
`70f11f7e02f9a9c352f7df6f449cfa0523a50e7aeb0439b0303f832e4af22151`).
There are 3,671 deferred sources and 85,741 source reuses; no additional JSON
equivalence matches were needed. Whole load/Save/cleanup takes 39.041 s and
peaks at 8,922,464,256 bytes working set. Evidence: `native-save-typed-sources.log`
and `.json`. This measures native writing with existing physical analysis;
it excludes the expensive first physical calculation after a cut. The follow-up
GUI build and both drawn-feature/cut checks pass (9.51 s total), followed by the
native STEP and physical-Save checks (2.35 s). Evidence: `build-probes-v3.log`,
`probes-v3-gates.log`, `probes-v3-native-gates.log`. The representative changed
geometry first-Save GUI run has not been repeated for this follow-up; the
installed local runtime is unchanged.

A separate read-only STEP test probe applies Green's theorem to extrusion
surfaces: their volume flux is independent of the extrusion parameter, allowing
one integration dimension to be removed analytically. It does not modify the
product integrator. General curved trim crossings of support knots, error
bounds, tensor results and lifecycle equivalence remain uncertified. Do not
promote this feasibility probe on the basis of one matching volume.

Builds and performance measurements were stopped during the user's STEP trial.
The user subsequently explicitly confirmed that both may resume; run them
serially and keep large measurements separate from compilation.

Localization review: no new or changed user-facing text; existing validation
messages are retained. Windows native and small GUI checks pass for the typed
follow-up. The large changed-geometry lifecycle check remains pending. Linux has
not been run.
The installed local GUI remains the previously verified Assembly Save/selection
build. No new public binary has been issued for this candidate.
