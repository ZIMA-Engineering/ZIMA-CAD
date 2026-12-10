# Repeated indexed vertices in object envelopes

## Candidate scope

The large ZE0064 Assembly repeatedly prepares object envelopes while constructing
scenes and publishing them to the viewer. The original implementation resolves
the owning frame and includes a triangle corner for every occurrence of its
vertex index. For a fixed owner/occurrence and immutable packet, including the
same vertex again cannot change the bounds.

The candidate retains the last owning `ModelEnvelope` node for each visited
vertex index within one packet. Map node addresses remain stable. A different
owner replaces that index's entry, so shared vertices across different owners
or occurrences are still evaluated in their respective frames. First-visit order,
coordinate arithmetic, nonfinite handling and invalid/partial index behavior are
preserved. Sparse or unindexed packets do not allocate the table. An edge resolves
its owning frame once before including its points. Empty edges create no bounds.

This changes no reference, placement, persistence, dimension value or layout
contract. It has no cross-call cache and never supplies geometry for modeling.
Localization review: no user-visible strings change. Linux is unverified.

## Preliminary experiment

The isolated triangle-table prototype passes 216 byte-exact matrix cases and
eight alternating pairs on the complete native Assembly, including all 8,182
owner/occurrence envelopes. The baseline/prototype timings in milliseconds are
257.636/219.779, 283.543/230.056, 286.643/230.566, 290.322/228.160,
283.855/239.115, 290.125/285.044, 295.406/236.484 and 315.672/233.468.
No Body calculation occurs. These are isolated function times, not complete
command gains (`build/envelope-experiment.*`).

The production candidate additionally avoids repeated edge-frame lookup and
avoids allocating a table when the packet has no index-sharing opportunity.
The permanent matrix compares with the frozen scalar implementation and adds
successive vertex, annotation-frame, owner and occurrence changes. Native, GUI
and complete-operation acceptance results are recorded below.

The frozen pre-change application is `zima-cad-cpp-envelope-baseline.exe`, SHA-256
`735D07F4DE39D584220D85AD303A6F87F0F818EDB2C01B598C8DBB01929D5B5C`.
Keep it unchanged through paired measurements and record memory peaks as well
as exact output, operation counts and time.

## Native verification

The candidate builds successfully. Appearance (25.82 s), viewer (1.03 s), Assembly
(0.81 s) and dimension-layout (7.09 s) contracts pass. The latter executes all
648 byte-exact envelope comparisons, independent occurrence/axis bounds checks,
actual dimension grips and native layout persistence
(`build/envelope-native-checks.log`).

The model-dimension command test initially failed before any envelope calculation:
its public-command fixture creates a modern symmetric Feature but requested the
old `parameter:length_forward` identity. It also compared a deferred physical
volume directly with 6,000. The fixture now checks its modern Feature definition,
uses `parameter:side0_length` consistently, measures an independent copy to verify
the 6,000 mm3 volume, and compares the live B-Rep, vertices, triangles, reference
identities and physical-analysis state exactly before/after the annotation edit.
No production dimension-resolution behavior was changed to accommodate the test.
The corrected command test passes in 0.36 s, covering native Part/Assembly
appearance, occurrence scope and Undo/Redo (`envelope-layout-fixture-checks.log`).
The two earlier failure logs are retained; they are not successful acceptance
runs.

The separate 144-case editing-layer presentation matrix passes in 15.43 seconds
(`envelope-editing-layer-checks.log`). The final production function also passes
the isolated matrix and eight alternating complete-Assembly comparisons:
279.494/212.833, 250.238/217.959, 246.802/193.097, 258.198/182.445,
249.929/185.026, 249.288/199.174, 255.975/208.255 and 260.551/200.138 ms.
All 8,182 envelopes are byte-exact and the Body calculation count remains zero
(`envelope-production-benchmark.out.log`). The function medians are
**253.107 -> 199.656 ms**, approximately **21.1%** lower. This saves about
53.45 ms per measured invocation; it is not the whole operation's speedup.

## Complete application acceptance, 2026-12-04

**Accepted.** The private application candidate is SHA-256
`000F24EB4CE1BA8F64E42EFE439D2103A90BE070D35A7C4437C5911791A96F03`.
Actual command-scene, refresh-scope, Assembly reference-tool and history-cursor
checks pass (`build/envelope-gui-run.log`, fixtures `tab-05c30a94`,
`tab-0560411e`, `tab-1aba865b`, `tab-c2d27008`).

Four serial, frozen A0/B0/A1/B1 runs on the private ZE0064 Assembly measure the
complete Point Feature confirmation, including the restored usable scene:
7,616.68/6,831.36 and 6,907.58/6,492.63 ms. The medians are
**7,262.13 -> 6,661.995 ms**, an **8.26%** reduction (600.135 ms).
Both pairs improve. These paired results must not be compared as if absolute
timings from earlier investigations were identical machine conditions.

All material coordinates, triangle indices, face/occurrence identities and
component fields remain exact. Each confirmation creates one ordinary document
transaction and performs zero Body calculations. Both variants have zero
discarded calculation-time component reference scenes and zero discarded
serialization preflight scenes; the calculation wrapper itself remains about
25.5 ms. The source fixture is never saved. Both executable hashes are checked
after the four runs (`build/envelope-comparison.json`).

Sampled process private-byte peaks are 17,297,911,808 and 17,274,990,592 for A,
17,636,388,864 and 17,120,030,720 for B. These are comparable variable process
peaks, not evidence of lower memory use. The added dense-packet temporary table
is eight bytes per vertex on this 64-bit build and is freed before return.

The original 845 x 742, DPR 1.5 navigation contract also passes
(`build/envelope-final-navigation.*`): all 64 hover identities retain digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five framebuffer goldens are exact; the other two differ by one intensity level
in one and six channels, within the established comparison tolerance. Orbit,
pan and zoom retain the document/base scene, with no GPU uploads, reference
rebuilds or Body calculations. The command still takes several seconds;
this optimization does not establish the one-second target. Linux and packaged
runtime verification remain outstanding.
