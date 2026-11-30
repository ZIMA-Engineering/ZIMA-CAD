# Customer-priority gear modeling roadmap

## Decision and sequencing

On 2026-11-30 the user selected gears, driven by a customer request, as the next
major modeling workstream. Finish the current Windows release, previously agreed
follow-ups and stabilization first. Assembly mechanisms are deferred; the choice
between mechanisms and gears is no longer open.

Implement in this order:

1. Cylindrical spur gears with straight teeth.
2. Cylindrical helical gears.
3. Bevel gear pairs.
4. Worm gear pairs.
5. Hypoid gear pairs.

Status: the [initial spur-gear research and numerical experiment](SPUR_GEAR_RESEARCH.md)
are complete. Pair design, generated roots, five undercut examples and bounded
involute approximation have numerical evidence. General cutter-envelope
trimming, complete solids, pair collision checks and product integration remain
pending. These features are not part of Windows 2026113005.

## Requirements captured from the user

- Research and classify the gear families before designing the commands.
  Reference/pitch geometry must be explicit and usable, not inferred from a
  coarse rendered tooth outline.
- Include tooth undercutting and profile correction/profile shift. Study the
  profile-shift coefficient x from the first spur-gear stage.
- Account for the actual mating gear and the gear pair's operating geometry.
  The user clarified that maintaining the same "pitch" in this request means
  maintaining **center distance between the two gear axes**.
- Retain a concrete research and verification case: the same large gear and
  fixed center distance, with interchangeable small pinions having 14 and 15
  teeth. The user reports seeing such a working arrangement. Establish the
  required module, pressure angle, corrections, clearances and feasible limits;
  do not assume that arbitrary gears can be interchanged this way. Profile
  correction and choosing a different integer tooth count are separate inputs
  to investigate together.
- The final 2026-11-30 decision is **one accuracy policy**, replacing the earlier
  request to investigate two or three selectable levels. Use adaptive curve
  construction with a measured/bounded error and preserve the same real root
  and involute definition. Display tessellation and manufacturing tolerance
  grades remain separate. Do not claim whole-gear performance from the measured
  inexpensive flank approximation alone.
- Correct generated roots, undercut, profile correction, center-distance changes
  and alternative integer tooth counts must belong to one coherent pair-design
  system. Tooth-count changes must report the changed ratio and test the actual
  fixed mate, rather than silently changing it or merely resizing a tooth.

## Requested editable construction for the first spur gear

The user confirmed the intended history: a starting plane, a cylindrical blank,
one parametric tooth-space removal, and an ordinary circular Pattern around the
gear axis. Keep the individual features editable. Link Pattern count to tooth
count and keep the tooth-space definition associated with the gear parameters.
The specific starting-plane/reference entry remains to be designed using the
existing shared placement contract; do not hard-code a global plane.

Trace the existing mechanical-feature and Pattern implementations before edits.
Preserve native feature identity, source ownership, preview/inspection, Undo/Redo
and persistence. The visible editable history does not require unnecessarily
repeating solid calculations: choose and measure the calculation path while
preserving its authored behavior and exact geometry within explicit tolerances.

## Research and design gates

- Use primary technical sources and applicable standards. Separate reference,
  base, tip/root and operating pitch geometry; determine conventions explicitly.
- Establish the generated tooth/root profile, correction limits, undercutting,
  interference, backlash and contact conditions. Verify a complete pair rather
  than accepting two plausible-looking standalone solids.
- Define numerical tolerances and independently checked equations. Compare
  model accuracy and complete-operation timings on representative tooth counts.
- Keep one Windows/Linux implementation and reuse existing dimensions, axes,
  shared dialogs, placement and feature/history rules. Paired design must respect
  one-way document dependencies and must not introduce cross-Part cycles.
- Agree native-format/persisted-contract changes under AGENTS.md before making
  them. Include the appropriate library/template verification and all five UI
  languages. Do not infer this approval from the roadmap decision alone.

The [research report](SPUR_GEAR_RESEARCH.md) records verified primary source
links, equations, the illustrative fixed-center 14/15 case, a proposed single
accuracy budget, reproducible C++ evidence and explicit implementation gates.
The next step is general cutter-envelope trimming and pair validation before
native document or GUI integration. The user requested no GUI windows during
the current background research; defer actual GUI checks until that constraint
is lifted.

Related agreed work:
[stabilization](verification/20261130-stabilization-plan.md) and
[Mirror symmetry axes in Drawing Show/Erase](DRAWING_MIRROR_SYMMETRY_AXES.md).
