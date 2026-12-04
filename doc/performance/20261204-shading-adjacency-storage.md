# Contiguous shading adjacency storage

Status: accepted after native, command GUI, complete Properties timing and
navigation/picking/image verification. Do not treat the isolated kernel timings
below as a complete command speedup.

## Cause and bounded change

The shaded triangle upload previously allocated and grew one adjacency vector
for each quantized display-smoothing position. A large Assembly contains many
such groups. The candidate counts valid corners, computes prefix ranges and
writes the same triangle/angle pairs to one contiguous vector. Group assignment
remains lazy for used vertices of valid triangles; unused vertices, invalid
indices and incomplete triangle tails keep their existing behavior.

The second pass inserts corners in the original triangle/corner order. It retains
the exact cross products, corner angles, ordered weighted sums, hemisphere rules,
normalization, native face/occurrence matching, degenerate fallbacks and existing
upload-local normal reuse. This is display preparation only: no CAD attachment,
surface equation, tessellation tolerance or persisted reference changes. The
same C++ implementation serves Windows and Linux. There is no new UI text.

## Isolated experiment

`build/shading-csr-benchmark.log` records 144 byte-exact matrix cases against the
frozen preceding implementation, followed by six alternating old/new runs on
the private `ZE0064-0000-0000.asmz` Assembly fixture. Every run compares all
22,109,076 vertex/normal floats byte for byte and confirms zero Body calculations.

| Pair | Before, ms | Candidate, ms |
| --- | ---: | ---: |
| 1 | 791.343 | 570.609 |
| 2 | 775.207 | 582.122 |
| 3 | 745.852 | 572.223 |
| 4 | 752.561 | 547.905 |
| 5 | 780.495 | 589.262 |
| 6 | 759.987 | 588.554 |

Median 767.597 to 577.1725 ms: 190.4245 ms / 24.81% in this helper only.

The production regression additionally covers six empty, incomplete, invalid
and degenerate adjacency cases against the existing independent reference (150
cases total). `shading-csr-native-checks.log` passes appearance (25.78 s), viewer
(1.17 s) and five-language translation/source/UI coverage (30.29 s).
`shading-csr-gui-checks.log` passes reference repair, Assembly command scenes,
refresh scope, reference tools and the history cursor.

`shading-csr-navigation-run.log` and `shading-csr-final-navigation.out.log` pass
12 orbit frames in each of three display modes, three pan and three zoom frames,
and actual mouse navigation. They retain document/kernel state and perform zero
GPU uploads or reference rebuilds during navigation. All 64 candidates from 24
hover samples retain the identity digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Six of seven framebuffer comparisons are byte exact; the remaining frame differs
in one color channel by one level, within the established image tolerance.

## Complete Properties operation

`build/shading-csr-comparison.json` records A0/B0/A1/B1 fresh processes. Each run
performs four real Point Feature Properties openings, two Cancels and two
unchanged OKs on the same unsaved private Assembly setup. All operations retain
the material, document state, exact identities and camera, with zero Body
calculations. Each opening publishes/uploads once; each close publishes once and
performs zero GPU uploads.

The eight-opening median changes from **7770.110 to 7553.550 ms**, a reduction of
**216.560 ms / 2.79%**. Pair medians are 7671.485 to 7509.540 ms and 7847.755 to
7553.550 ms. Both pairs improve; this still does not meet the one-second target.

Cancel medians are 214.2765 to 222.4800 ms, and unchanged OK medians are 215.7765
to 234.7170 ms. These are small absolute increases, not closing speedups. The
shader helper does not run on these zero-upload closes; the two paired close
results also vary in direction. Retain the measured observations without
attributing an improvement or a proven regression in closing to this helper.

Observed peak working sets are 18.088/18.091 GB before and 18.066/18.092 GB after;
peak private bytes are 19.066/19.060 GB before and 18.991/19.029 GB after. These
are comparable whole-process measurements, not evidence of a material memory
reduction.

The frozen whole-application baseline is
`zima-cad-cpp-shading-csr-baseline.exe`, SHA-256
`1A69644ADC7C93654BD97810A8EBCE9BC5BEABAC6A431C38C1EB0CA9331D30FD`.
It includes the preceding accepted optimizations and reference repair guide.
The measured candidate SHA-256 is
`FAB26C064DC1CD4F84A3F59300A0F0F81BABB30B5C64339EF950BDCAFFEE0779`.
It is retained privately as `zima-cad-cpp-shading-csr-accepted.exe`.
The candidate also removes a spurious repair error after cancelling a missing
source picker; that guide is not entered by the Properties performance fixture.
No user source documents or normal development executable are replaced by this
experiment. Linux and packaged-runtime verification remain pending.
