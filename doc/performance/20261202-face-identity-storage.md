# Shared face identity text

Status: rejected after complete-operation measurements, Windows,
2026-12-03. The face owner/key representation and its adapters have been removed.
The previously verified immutable occurrence paths remain in use.

## Decision from complete operations

Four serial runs used baseline/candidate/candidate/baseline order, the same
executable directory and dependencies, and the same large copied Assembly.
No builds or other tests ran concurrently. All four complete command and
appearance lifecycles passed. Their View geometry counts and per-operation
publication, upload, adjacency, appearance and source-refresh counts matched.
The scene contained 1,228,282 display triangles and 207,094 original edges at
861 by 742 logical pixels, DPR 1.5. Two runs per binary are observations on this
machine, not a statistically established small speedup.

| Complete operation | Baseline median (ms) | Candidate median (ms) | Time reduction |
|---|---:|---:|---:|
| Point opening | 911.67 | 896.24 | 1.7% |
| Feature opening | 976.78 | 963.74 | 1.3% |
| Point Feature opening | 869.40 | 925.81 | -6.5% |
| Pattern opening | 788.92 | 814.23 | -3.2% |
| Command Cancel | 196.43 | 230.16 | -17.2% |
| Open component source | 977.19 | 1,036.38 | -6.1% |
| Return to Assembly, fully ready | 11,223.45 | 10,979.50 | 2.2% |
| Appearance return to Assembly, fully ready | 11,058.05 | 14,413.90 | -30.3% |
| Source appearance Undo | 523.37 | 582.88 | -11.4% |

The isolated copy improvement did not translate into a consistent improvement
of the requested complete operations. The added representation is therefore
not retained. Some appearance-dialog microoperations improved, but that does
not outweigh the inconclusive primary commands and slower affected lifecycles.
Both implementations retained the immediate tab presentation; its pooled
median was 14.62 ms for the baseline and 15.91 ms for the candidate. These
numbers are deliberately separate from fully-ready refresh latency.

Evidence: `build/face-abba-{a1,b1,b2,a2}-commands.{out,err}.log` and
`build/face-abba-comparison.json`. Candidate application SHA-256:
`0eccc50d93c9692a73d3c25c471d1fa17693fc93d8a7fa34dfd01d496bf353da`.
The candidate source is retained only in disposable verification storage.
The 97 exact fingerprint checks remain useful regression coverage for the
retained occurrence-path representation. The sections below document the
rejected experiment, rather than the current product representation.

## Measured reason and scope

After the occurrence-path change, copying the large Assembly reference packet
still takes hundreds of milliseconds. Each triangle retains its real face
identity, but copying its owner and semantic strings separately repeats heap
allocations for the same text. This candidate shares immutable text for those
two `FaceReference` fields using the same value contract already verified for
occurrence paths. Other owner/key fields remain ordinary strings.

The representation is factored into `ReferenceText`; `ReferencePath` remains an
alias with its existing path-prefix helper. Copying retains the immutable value;
assignment replaces only the receiving handle. Content equality, lexical order,
hashing and exact native JSON strings remain the contract. UUID generation,
identifier lengths, face ownership, occurrence encoding and document format
versions do not change. There is no global pool or required external cache.

Consumer adaptations explicitly borrow `const std::string&` when a C++ generic
algorithm or heterogeneous initializer requires that exact type. Authored key
construction still produces the same string, then replaces its immutable handle;
it never appends into storage shared with a previous result.

## Isolated paired study

The unchanged large Assembly contains 1,242,490 original triangle-reference tags
and displays 1,228,282 triangles. Its tags contain 870 distinct owner strings and
32,478 semantic strings. The study alternated ordinary/shared construction and
copy order in three passes. Every copied byte was checked both before and after
the source containers and temporary interning pool were destroyed.

| Field | Pass | String build (ms) | Shared build (ms) | String copy (ms) | Shared copy (ms) |
|---|---:|---:|---:|---:|---:|
| Owner | 0 | 74.304 | 26.068 | 129.590 | 13.433 |
| Owner | 1 | 82.177 | 28.069 | 77.555 | 14.741 |
| Owner | 2 | 81.765 | 27.773 | 75.994 | 13.593 |
| Semantic | 0 | 67.110 | 46.262 | 95.529 | 14.279 |
| Semantic | 1 | 66.320 | 49.158 | 58.526 | 12.607 |
| Semantic | 2 | 63.221 | 40.092 | 61.707 | 12.706 |

Median owner copy fell from 77.56 to 13.59 ms and semantic copy from 61.71 to
12.71 ms. These are isolated storage observations, not command or regeneration
speedup claims. Initial Assembly opening took 122.99 seconds in this run;
no cold-loading improvement is inferred. Evidence:
`build/face-identity-study-identity-faces.out.log` and `.err.log` (exit 0).

## Required integration gates

The fingerprint regression adds 97 snapshots: one baseline and three independent
text replacements for each of 32 face-reference slots in ordered/reverse limits,
Feature datums, threading, surfaces, FORM, projection, wrapping and drilling.
Embedded NUL, Unicode and authored `+0`/`-0` text distinguish exact bytes.
The snapshots were captured using the pre-change kernel API library (built
2026-12-02 21:09:40, SHA-256
`9ae48f08bf0e2da9ebbb4c670bf698d7ddf02328dba1f44beaff7d152b72f38c`)
and the original FaceReference layout. This checks preservation of the existing
encoding; it does not assert that every optional field independently invalidated
that previous encoder. The integrated encoder passed all 97 exact comparisons
and the existing history invalidation/prefix checks (exit 0,
`build/face-identity-fingerprints.log`). The immutable-value test also passed
exact bytes, native JSON, lexical order, lifetime, replacement, face copies and
concurrent readers (`build/face-identity-values.log`). These checks ran during
compilation and are correctness evidence, not performance measurements.

The rebuilt native matrix passed all 25 tests in 123.18 seconds
(`build/face-identity-native-gates.log`). It covers history fingerprints and
boundary references, Boolean ancestry and direct edge treatment, compressed
native packets, derived copies, exact surface/curve placement, viewer and
Assembly/Workspace contracts, midpoint and owned/context reference refresh,
reference transforms, appearance, measurement dimensions, Drawing handedness and
sources, and Wrapping/Projection persistence. All five localization catalogs
still have the same 3,918 keys, nonempty translations and no duplicates
(`build/face-identity-localization.log`); this change adds no UI text.

The pre-change application is retained only as a disposable benchmark executable
beside the same runtime dependencies. SHA-256:
`f1850d59ec59c19a9536560c8f4092ec6e32249c0dfe1b6d2a0090c0bcf110b6`.
It includes the earlier reference-suffix reservation and immediate-tab changes.

The first rebuilt GUI matrix passed 12 of 13 checks in 247.99 seconds
(`build/face-identity-gui-gates.log`): component Properties, Derived Copy,
Feature, Assembly display refresh, refresh scope, selection filters, external
face references, associative Drawing clearance, Boundary Surface, Surface
Intersection, Projection and Shell source entry. The Detail placement check
failed once: its elliptical crop frame retained the correct 226 by 166 size,
but its center differed from the synthetic mouse destination. The unchanged
executable then passed three consecutive focused repeats in 13.89 seconds
(`build/face-identity-detail-repro.log`). This does not establish a cause or a
fix. The test now records incoming mouse positions and whether they are native
events when that assertion fails. It passed in the rebuilt GUI matrix and
again after removal of the later reservation experiment; neither pass establishes
a cause for the original intermittent failure.

The complete command/appearance comparison above rejected this candidate before
the additional large navigation run. Do not treat the earlier occurrence-path
framebuffer check as verification of this rejected representation. After its
removal, the rebuilt native matrix passed 25/25, the GUI matrix passed 13/13,
and the original large candidate stream and framebuffer comparison passed.
Those checks included a separate reference-packet reservation experiment, which
was also rejected after complete-operation measurements. After removing that
reservation, the viewer, Assembly refresh, exact-face entry and Detail GUI checks
passed 4/4 in 40.30 seconds. See
[the separate reservation record](20261203-reference-packet-reservation.md).
The intermittent Detail assertion remains unexplained.

No user-visible text changed. Linux and packaged execution remain unverified.
