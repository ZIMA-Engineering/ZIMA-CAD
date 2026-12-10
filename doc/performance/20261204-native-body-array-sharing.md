# Retaining shared native Body arrays during loading

Status: accepted and closed. Exact-output, native, command GUI and large-Assembly
navigation checks pass. Six alternating full loading runs show a 20.79% improvement.

## Measured reason and scope

The private instrumented `part-8` load takes 10.376 seconds: 2.910 seconds expand
the cache DAG and 2.358 seconds construct the final Body packet. Only 39.9 ms
decode the binary viewer arrays. Its expanded cache contains about 44.96 million
JSON nodes. Shared array copies account for about 23.01 million copied nodes;
these nested counts are not additive with copies of parent Body objects.
See `build/native-packet-profile.log` and `build/cache-block-profile.log`.

The candidate retains immutable JSON arrays at explicitly declared Body packet
fields until typed loading consumes them. It does not change the stored format,
mathematics, authored content, topology identity or typed result ownership.
Part loading opts in; generic unpacking and Assembly cache consumers keep the
ordinary expansion contract. No native file conversion or UI change is involved.

The complete reachable DAG is validated for reference shape, backward-only
ordering and expanded depth before any compound value is moved. A schema walk
starts at the declared current final Body and follows its known history and
measurement-source fields. It identifies supported array fields by their schema
location, never by an object's apparent shape. A pooled array is retained only
if every reference slot is a supported consumer in every semantic context in
which its containing block is reached. The walk tracks a block separately for
each context; an unknown use of a shared parent disqualifies its child arrays as
well. An unknown consumer forces ordinary expansion. Child reference slots precede the first
consumer, so arrays are complete before being moved into the immutable pool.
The file-local pool outlives typed loading, including its joined worker tasks.

## Required acceptance

Compare expanded JSON against an independent ordinary reader, including shared
parents, repeated arrays, unknown consumers, nested history, malformed values,
depth boundaries and changed content. Compare exact serialized native packets
and authored definitions on representative files. Verify cold load, source edits,
native save/reopen, Undo/Redo, current topology and history boundaries. Measure
complete Assembly open/first presentation and memory in alternating processes,
then run actual command selection/navigation checks. Reject the candidate if
these checks fail or complete-operation benefit does not justify the added code.
Linux verification remains outstanding.

## Functional and representative packet checks

The cache contracts compare five read paths against an independent recursive
decoder: const input, owned input, shared strings, shared strings plus arrays,
and shared arrays without shared strings. Existing randomized DAG and malformed
reference/depth checks include the new paths. Added cases cover declared nested
history/measurement routes, shared parents, direct and indirect unknown consumers,
independent edits after pool destruction, changed appearance, and exact-curve
validation. All pass in `build/native-array-sharing-cache-tests.log`.

The native document suite passes cold reopen, Unicode/CJK paths, Part/Assembly/
Drawing storage, template context, source handoff, changed sources, nested
occurrences and Undo/Redo. The Assembly profile command suite passes; translation
coverage and catalog checks pass for five languages. The final focused CTest run
passes 3/3 in 39.56 seconds (`build/native-array-sharing-native-checks.log`).
No new user-visible strings were introduced.

`build/native-array-sharing-final-representative.log` compares the actual current
cache payloads of three private Parts with sharing disabled/enabled/enabled/
disabled. All four full typed-packet serialization hashes agree for each file:

| Part suffix | Complete packet SHA-256 |
| --- | --- |
| `part-8` | `13937bc801aecac9ca2d56ecbbf3cd4dfc344c35b8a6b4cdace51ad23104ee6d` |
| `part-2` | `1bd2a1062926532dedff90bb85fb9d37b45e01b0e8458f72630a7b77cb9a4271` |
| `part-46` | `d242bf6ea2a6abd5bef8b19056634274c244bf024d8a66f5ae2fdc7e4b5453ec` |

Each shared read retains eleven declared arrays. Median isolated times follow:

| Part suffix | Ordinary expansion | Shared expansion | Ordinary typed load | Shared typed load |
| --- | ---: | ---: | ---: | ---: |
| `part-8` | 2,710.265 ms | 709.8625 ms | 2,432.940 ms | 2,524.905 ms |
| `part-2` | 434.8955 ms | 99.4196 ms | 476.961 ms | 459.209 ms |
| `part-46` | 458.057 ms | 84.76215 ms | 541.9535 ms | 444.107 ms |

Typed loading of the largest packet is slightly slower; combined expansion plus
typed loading still decreases from 5,143.205 to 3,234.7675 ms. These timings omit
file reading, decompression, initial JSON parsing, verification serialization and
temporary retirement. They are not complete Part or Assembly opening times.
Whole-application measurements are recorded below.

## Complete Assembly opening

`build/native-array-comparison.json` records six fresh processes in A0/B0/A1/B1/
A2/B2 order on the same private ZE0064 Assembly. Timing ends at its first
presented frame. No concurrent builds or calculation tests ran during the series.
Baseline SHA-256 is `43310DFA84F1B1869CBB560A7989E45B9C345B27564AA714F490E4620028EE4F`;
candidate SHA-256 is `563B3A1FE093D9B4223863BD0E2AD69A7C8908BC5F9A3C6EBDDC0142E52F9E71`.

| Trial | Ordinary read | Shared arrays |
| --- | ---: | ---: |
| 0 | 64,361.3 ms | 50,545.6 ms |
| 1 | 62,614.5 ms | 49,864.6 ms |
| 2 | 63,792.4 ms | 50,530.5 ms |

The median decreases by 13,261.9 ms, from 63,792.4 to 50,530.5 ms (20.79%). All
three pairs improve. Summed native Part load medians decrease from 39,011.099 to
25,803.186 ms; nested cache expansion (including decompression) decreases from
16,907.249 to 9,955.082 ms. Typed final-packet construction stays close, from
10,534.647 to 10,355.595 ms. Do not add these nested measurements together or
attribute the unchanged rendering phase to this read-path change.

Every process presents 1,289,386 vertices, 1,228,282 triangles, 198,737 display
edges, 207,094 reference edges, 131,111 points and 2,774 axes at 861 by 742 logical
pixels, DPR 1.5. Working-set medians are 14,253,010,944 and 14,231,683,072 bytes;
sampled private-byte medians are 14,815,334,400 and 14,870,671,360 bytes. Memory
is comparable; one-second process sampling does not establish allocation peaks.

Actual command GUI checks pass: `ASSEMBLY_COMMAND_SCENE` (`tab-7502b125`),
`DERIVED_COPY` (`tab-1b843aeb`), `ASSEMBLY_HISTORY_CURSOR` (`tab-3ca9ba9a`) and
`REFRESH_SCOPE` (`tab-99cec6b8`). This includes source invalidation, retained
Point/Pattern inputs, rollback and Cancel restoration.

Final large-model navigation passes in `build/native-array-final-navigation.out.log`.
All 64 hover candidates retain the baseline identity digest
`723f4ba666d99d7850ce950f81bd27502fd8c06c998d0aefc4e224fc16940ba7`.
Five of seven framebuffer comparisons are exact; the other two differ by one
and six color channels, respectively, with maximum difference one, within the
pre-existing tolerance. Twelve orbit frames in each of three display modes,
three pans, three zooms and actual mouse orbit preserve documents, the base
scene and kernel calculation count. Navigation performs no mesh uploads or
reference rebuilds. Its 845 by 742 viewport matches the historical golden,
not the loading benchmark viewport, so their frame timings are not compared.

The accepted executable is frozen as
`build/cpp-windows-release/zima-cad-cpp-native-array-accepted.exe`, with the
candidate hash above. The user's normal executable and development launcher
have not been replaced by this isolated verification build. Linux verification
remains outstanding; the implementation is shared C++ with no platform branch.
