# Cold Point Properties reference preparation

Status: rejected after complete-command measurements. The candidate code and
temporary diagnostic phases were removed. Previously accepted optimizations
remain unchanged.

## Trace

The accepted baseline is `zima-cad-cpp-native-array-accepted.exe`, SHA-256
`563B3A1FE093D9B4223863BD0E2AD69A7C8908BC5F9A3C6EBDDC0142E52F9E71`.
The private large-Assembly Properties fixture adds a small occurrence, a Point
Feature and then a Pattern. Opening the Point Feature rolls back before the
Pattern, changing the display from 1,289,662 to 1,289,524 vertices and from
3,685,590 to 3,685,218 triangle indices. Therefore the existing exact upload
comparison correctly rejects complete GPU reuse. Removing that check would
display downstream material inside the history edit session.

Temporary diagnostic output is recorded in
`build/cold-properties-diagnostic-point-properties.*`. Its first opening is
10,441.2 ms; three repeated openings are 492.837, 504.191 and 527.326 ms. No
material calculation occurs. Diagnostic-only viewer changes were removed.

The second diagnostic splits Point reference preparation without changing its
result (`build/cold-reference-phases-properties.*`):

| Phase | Time |
| --- | ---: |
| Build actual history input scene | 1,892.146 ms |
| Copy its reference packet | 346.642 ms |
| Convert exact supporting-surface frames | 181.761 ms |
| Append the small datum suffix | 196.116 ms |
| Pending feature placement | 0.192 ms |

Complete first opening is 8,957.8 ms; repeated openings are 459.729, 457.248 and
458.886 ms. These two exploratory runs are not an A/B comparison. The placement
number concerns this pending feature's placement, not solving every Assembly
mate, and neither run justifies reducing supported surface/reference kinds.

## Candidate

The normal published-scene branch already copies its reference prefix into
arrays with capacity for the datum suffix. The freshly built Point history-input
branch did not: appending the same small suffix relocated the large prefix.
Both branches now use the same local copy lambda, reserving the six vectors
before their existing assignments. Frame conversion, append order, exact
geometry, reference identities, source invalidation, history suppression and
confirmation remain unchanged. The ordinary input scene is still prepared.

This changes only transient allocation capacity in the app command. There is
no native-format change, new persistent state, placement-solver change or new
user-visible text. Both platforms share the implementation. Linux and packaged
runtime verification remain outstanding.

## Acceptance plan

Run the existing actual GUI command/history/source-invalidation checks, which
compare fresh and retained reference packets, handle source edits and native
reopen, and check Cancel and unchanged OK. Measure alternating complete cold
and repeated Point Feature openings against the frozen baseline, with identical
fixture and operation counts. Retain the candidate only if full-command
measurements show a useful improvement; saving one isolated allocation phase
is insufficient.

## Results and rejection

Actual GUI checks `ASSEMBLY_COMMAND_SCENE`, `ASSEMBLY_HISTORY_CURSOR` and
`REFRESH_SCOPE` passed (folders `tab-e5b996d6`, `tab-3d88ea50`, `tab-9f099947`).
All measured Properties operations passed; first opening published once with one
GPU upload, subsequent operations published once without upload or material
calculation. Cancel and unchanged OK retained their transaction contract.

| Trial | Baseline cold opening | Candidate cold opening |
| --- | ---: | ---: |
| A0 then B0 | 9,616.66 ms | 8,762.08 ms |
| A1 then B1 | 8,431.59 ms | 7,571.47 ms |
| A2 then B2 | 7,552.89 ms | 7,577.36 ms |
| B then A (reversed order) | 7,667.10 ms | 8,969.83 ms |

The initial sequence drifted faster for both executables, including repeated
openings and closing paths untouched by the candidate. Reversing the order
reversed the apparent benefit. Combined cold medians are 8,049.345 ms for the
baseline and 8,169.72 ms for the candidate. These noisy measurements do not
demonstrate a useful full-command improvement; no percentage speedup is claimed.
Evidence is in `build/cold-reference-capacity-comparison.json` and
`build/cold-reference-reverse-comparison.json`. Both runners checked executable
hashes before and after the measurements.

Restore the pre-experiment `primitive_properties.cpp`; its already accepted
published-scene reservation and retained Point input remain intact. No native
format, factory asset, UI string or localization catalog changed.
