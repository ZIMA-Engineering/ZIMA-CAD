# Explicit Assembly regeneration on Windows, 2026-12-15

## Scope

The Workspace checks each distinct closed Part path and document ID again
on the next explicit calculation. Repeated occurrences in one calculation
can use the same validated native source. Open Parts take precedence. The
open-file timestamps rule out impossible aliases for this traversal only.
A matching timestamp or a failed lookup still uses the normal file identity
check. The existing native cache still relies on file modification times.

For a composition that passed the existing body and hierarchy comparisons,
reuse now precedes scheduling Assembly-owned work. Branches with mates,
derived copies, cuts, sketches, sections and other authored operations
retain their full calculation path. Source validation still visits the
descendants. Empty mate graphs need only restore placement validity on
active occurrences. Suppressed components keep their previous state.

## Measurement

A release-mode Windows probe invoked the full Workspace regeneration command
on a copy of a working assembly with 472 occurrences. The measurement starts
after loading and after each placement edit. It excludes drawing the next
frame. The same probe was linked against the previous and changed libraries,
in that order. Both runs completed the timed sections without a concurrent
build. This is one local comparison, not an estimate for network shares.

| Regeneration | Previous (ms) | Changed (ms) |
| --- | ---: | ---: |
| First call | 101.68 | 86.78 |
| No change, median of two | 78.05 | 63.85 |
| Changed position, median of six | 107.36 | 78.09 |

The probe alternated a 0.25 mm X translation and its inverse on the first
component of the immediate subassembly. The modified runs ranged from
103.36 to 115.04 ms before and 76.28 to 81.24 ms after. No call advanced the
top-level history revision or invoked a solid calculation. Both final scenes
had 6,330,810 triangle indices and 1,828,897 vertices. On the changed build
the source-refresh diagnostic recorded 80 repeated native Part lookups
avoided per call. After warm-up it reused 19 of 19 composed branches with
no edit and 18 of 19 after each edit.

An intermediate run with lookup reuse alone and concurrent development
activity was slower. These timings describe the combined changes only.
The separate [placement preview measurements](20261215-assembly-translation-preview.md)
include rendering and measure a different interaction.

## Regression coverage

The Workspace test compares full serialized scenes and definitions against
an independent fresh composition. It covers external saves, open unsaved
edits, repeated sources, Undo and Redo, a moved subassembly, file aliases,
timestamp collisions and suppressed placements. The component query fixture
uses two distinct mate row IDs for the same target so dependency grouping
can be exercised with a valid native definition. No user-facing strings
or native formats changed in this optimization.

## Point previews

On the first Point command after loading a root Assembly, an unnecessary
source refresh invalidated the displayed scene. This reproduced in the
previous Windows binary as well. A Point preview can now keep its exact
published packet while the active source, scene identity, occurrence path
and publication stamp are current. A commit or replacement mesh follows
the full refresh path.

The Windows Assembly curves GUI test checks zero dependency refreshes and
zero base mesh replacements for retained Point edits and cancellation.
It exercises repeated XYZ edits, reference replacement against a complete
resolution, forced publication invalidation, commit, Undo, Redo and saved
coordinates. The fallback and commit both refresh their dependencies.
