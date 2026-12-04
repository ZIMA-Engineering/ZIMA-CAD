# Repeated Part sources during Assembly calculation

Status: the source-sharing change is retained. Windows Release, the focused
native tests, eight dependent native/GUI gates and the complete large-fixture
Properties benchmark passed. The measured benefit is in explicit calculation
and memory; ordinary Properties latency is not improved by this change alone.

The large existing-Properties benchmark spends substantial time preparing its
Point Feature. Tracing `Workspace::refreshed_assembly` found that each occurrence
of a closed Part independently loads the same native document and builds a new
source snapshot. Open Parts already reuse their current runtime snapshot. Nested
Assemblies repeat the closed-Part work while traversing the same dependency tree.

One explicit calculation now owns a map of loaded Part states, keyed by the exact
resolved source path and source/Family document identity. Recursive Assembly
traversals share this map. Each entry retains the established native loader,
identity validation, Part source calculation, appearance and metadata extraction.
Occurrences keep their own placements, visibility, suppression and overrides.
Open, unsaved Parts take precedence before consulting the map.

The map is destroyed after that calculation; a later calculation rereads saved
sources and sees current open-document state. It is not a persistent cache,
sidecar, revision pin or new file format. Assembly loading, mate solving, derived
copies, cuts, cycle detection and the protected placement solver retain their
existing behavior. This change only removes repeated Part loading and snapshot
creation inside a single operation. It does not yet deduplicate calculation of
repeated nested Assemblies.

The native regression covers eight differently placed occurrences,
including hidden and suppressed occurrences; exact native output against an
authoritative open-source oracle; shared source allocation; a saved source edit
between calculations; an authoritative unsaved source edit; unchanged previous
snapshots; unchanged owning document/revision; no implicit save or opened tab;
no Part body calculation during dependency preparation; identity mismatch
rejection after a positive filename lookup; and distinct files sharing a
document identity without aliasing their different calculated shapes.

Windows executable SHA-256:
`57d6562c488acb9c6e9d58bbc3f46b8a9def7ff7a11b25a4845603b110441145`.
The focused workspace test passed in 1.61 s; this is a correctness gate, not a
performance comparison. The dependent set passed 8/8 in 51.40 s: derived copies,
component sources, Family tables, Assembly cut history, Assembly profile
commands, actual Component Properties/reference interactions, Assembly refresh
and refresh scope. Logs are `build/assembly-calculation-sources-contract.log`
and `build/assembly-calculation-sources-dependent-gates.log`.

The expanded native gate also compared repeated, rotated nested Assemblies and
a direct occurrence sharing their Part source with the authoritative open-Part
oracle. Complete serialized results matched, with no body calculation, opened
source tab or owning-document mutation. It passed in 1.11 s; see
`build/assembly-calculation-sources-nested-contract.log`.

During the build, an app-local deployment step reported a locked `Qt6Core.dll`
while the already-linked native test was running. The build completed. The
destination and pinned SDK DLL were checked afterward and have the identical
SHA-256 `37fde8ebd11b474b806a1cf8d4564780dc51afdad3ac3611cd0aa92982f73687`.
The dependent tests ran after the complete build. Further runtime tests and
link/deployment steps are kept sequential.

No user-visible text changed; localization review found no new strings in any
of the five supported languages. The same shared C++ implementation serves
Windows and Linux. Linux and portable-package verification remain outstanding.

## Large-fixture measurement

The complete benchmark from
[the existing-Properties record](20261203-existing-assembly-properties.md) ran
again with the source-sharing executable above and the same fixture, viewport,
renderer and checks. All 16 open/close pairs passed native-definition, revision,
camera, material-count and no-body-calculation checks. The fixture was not saved.
Logs: `build/existing-properties-shared-sources-properties.out.log`, `.err.log`
and `.memory.json`; derived comparison:
`build/assembly-calculation-sources-comparison.json`.

| Observed operation/resource | Before | Source sharing |
| --- | ---: | ---: |
| New Point Feature confirmation, including the completed frame | 318,846 ms | 260,226 ms |
| Peak sampled working set | 34,891,247,616 bytes | 31,953,928,192 bytes |
| Peak sampled private allocation | 37,081,247,744 bytes | 33,997,701,120 bytes |
| Complete verification process, including setup and shutdown | 1,136.20 s | 1,098.36 s |

In this serial pair, confirmation was 18.39% shorter and peak working set was
2.736 GiB (8.42%) lower. These are measurements of one fixture/run per build,
not a universal speedup or repeated statistical estimate. The four existing
Properties types remained around 19--22 s to open and 9--12 s to close; their
small timing differences do not establish an interaction improvement. The
one-second target remains unmet. No other build or runtime test ran concurrently
with this benchmark; source review and preparation of subsequent changes did.

## Additional empty-consumer work, prepared separately

Two further changes were built after the source-sharing measurement and are
**not in that measured executable**:

- Dependency preparation does not call the construction carrier when both its
  owned construction and Sketch-container collections are empty. Component
  placement, derived copies and final scene validation still run.
- Assembly cut calculation prepares its common reference packet only when a
  cut/profile definition exists. Standalone Sketch intersections, derived copies
  and Section placement/intersections still execute through their existing
  paths; they have their own current geometry sources.

These guards remove work with no consumer. They do not specialize or alter any
placement solver. Ten affected native gates passed, including repeated nested
source sharing, standalone Sketch intersections with no cuts, derived copies,
Family, Assembly curves/cuts/profiles/Sketch properties and Section references.
The Section check moves an occurrence from X = 25 to 39 and independently checks
its dependent plane at X = 42, stable references, no material calculation and no
mutation of the live document. Assembly refresh and refresh-scope GUI gates also
passed. The new Component Properties source-invalidation check exposed a stale
dialog snapshot, documented and corrected in
[the Properties record](20261203-existing-assembly-properties.md); it subsequently
passed with both refresh GUI gates. Logs are
`build/assembly-empty-inputs-component-preview-gates.log` and
`build/component-current-source-gates.log`. The combined candidate completed the
large-model benchmark with all checks passing. Point Feature confirmation was
234,820 ms, 9.76% shorter than the 260,226 ms source-sharing run. This comparison
also includes the Component lifecycle repair and is not an isolated measurement
of either guard. Complete timings, memory, executable and log identification are
in [the Properties record](20261203-existing-assembly-properties.md).
