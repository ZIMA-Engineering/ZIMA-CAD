# Customer-priority gear modeling roadmap

## Decision and sequencing

On 2026-11-30 the user selected gears, driven by a customer request, as the next
major modeling workstream. Finish the current Windows release, previously agreed
follow-ups and stabilization first. Assembly mechanisms are deferred; the choice
between mechanisms and gears is no longer open.

Implement in this order:

1. Cylindrical spur gears with straight teeth.
2. Cylindrical helical gears.
3. Internal cylindrical gears, exposed through a separate command sharing the
   gear parameter system. This addition was requested on 2026-11-30; research
   generated roots and internal gear/pinion interference independently before
   implementation. It does not delay the current external spur-gear stage.
4. Bevel gear pairs.
5. Worm gear pairs.
6. Hypoid gear pairs.

## Point-based assembly placement requested on 2026-12-01

The user proposes an ordinary associative Point on the exact pitch circle,
combined with a reference face, as the attachment for the next gear. Prefer
this reusable Point/container-reference workflow over a separate private
gear-placement system. This is a design requirement, not an implemented Assembly
mate or mechanism claim. A possible future gear-pair helper must consume these
same public references rather than invent a second solver.

The user subsequently clarified the workflow and scheduling: author one
associative Point inside each source Part, then join those Points in the owning
Assembly with the required orientation references. Implement this as a separate
follow-up after the current gear work; do not make a new pair-placement command
a prerequisite for completing the present modeling tasks.

- Resolve the point from exact authored pitch geometry and the selected face
  support. Where two constraints have multiple intersections, preserve the
  chosen solution through edits, regeneration, Undo/Redo and native reopening.
  An unavailable reference keeps the last valid frame and reports the broken
  dependency; it must not silently jump to the opposite intersection.
- A point defines position. A face normal and an axis/tangent or a specified
  shaft angle supply the remaining orientation constraints as needed. Do not
  claim that coincidence of two arbitrary pitch points establishes correct
  gear mesh or tooth phase by itself.
- Cylindrical members use parallel axes and the pair's operating center
  distance. Internal and external pairs have distinct signed geometry;
  reference circles need not equal operating pitch circles for shifted pairs.
- Bevel members share the exact pitch-cone apex. Their cone angles sum to the
  shaft angle and their reference-section circles share the intended point on
  the common generator. A selected reference face must not accidentally move
  that reference section to another axial station when gear width changes.
- A right-angle worm pair has skew axes separated by its center distance;
  there is no shared axis-intersection apex. Preserve the worm's handedness,
  axial phase and the wheel throat's reference section. A hypoid pair will
  additionally require its independently established offset/pitch geometry.
- Verify tooth phase and physical contact independently of the placement
  constraints. The assembly owns placement only for its immediate components;
  preserve occurrence paths and one-way dependencies when points belong to
  inserted Parts or nested Assemblies.

Static placement belongs to this reference design. Coupled angular motion,
signed tooth/start ratios and driving one remaining rotation belong to the
later mechanisms stage, after the gear geometry is complete. Do not lock both
rotations independently and then add a redundant motion constraint.

The user explicitly separated Assembly drawing/installation placement from
mechanisms: existing Point/face references are sufficient for the former when
the Point can follow the actual tooth geometry. Do not implement a new Assembly
connection system now. Later mechanisms use their own joints, motion axes and
gear-ratio relationships; a static assembly connection must not implicitly
become the law controlling motion. Reuse geometry as appropriate without
conflating these two kinds of constraints.

Status: the [initial spur-gear research and numerical experiment](SPUR_GEAR_RESEARCH.md)
are complete. Generated roots, undercut trimming, bounded curve approximation,
complete OCCT solids and fixed-center pair checks now have finite numerical
evidence. Native command, GUI, drawing, persistence and placement checks now pass
on Windows; [acceptance details](verification/20261130-spur-gear-native.md) record
their scope and limitations. Signed Windows 2026113006 is now published;
[public acceptance](verification/20261201-windows-3006-public.md) covers its
signature, downloads, factory assets, packaged GUI and both updater checks.
These spur features first ship in 2026113006. Helical product integration passes
[Windows native/GUI acceptance](verification/20261201-helical-native.md) and ships
in signed Windows 2026120101, with [public acceptance](verification/20261201-windows-0101-public.md) complete; see the
[helical evidence and limitations](verification/20261201-helical-solid-research.md).
The editable bending presets, implemented and verified in `075b1698c`, also ship
in 2026120101. Neither addition is included in the earlier 2026113006 archive.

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
The section starts in the owning Body's local XY plane, with independent widths
in both local Z directions. Use the existing shared placement contract; do not
hard-code a global plane or create an additional construction axis. The first
tooth's reference-circle flank point defaults to positive X in the existing XZ
plane. See the [approved implementation scope](SPUR_GEAR_IMPLEMENTATION.md).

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
The implemented external spur stage includes cutter-envelope trimming, pair
validation and native document/GUI integration. The user has approved the native format scope for
spur and helical gears and explicitly allowed GUI testing again. Internal gears
are a subsequent addition, not an already implemented capability.

Related agreed work:
[stabilization](verification/20261130-stabilization-plan.md) and
[Mirror symmetry axes in Drawing Show/Erase](DRAWING_MIRROR_SYMMETRY_AXES.md).

## Next release with helical gears: editable bending presets

The requested model-View pitch circle is implemented as a derived local-XY
datum using the existing Axes visibility switch. Native geometry, Assembly
occurrences, Drawing non-duplication and actual GUI checks passed on Windows;
see [the verification record](verification/20261201-gear-pitch-circle-view.md).
It adds no history object or document-format field.

The user explicitly scheduled this work for the release after the external spur
gear release, together with helical gears (2026-11-30). Preserve all custom
catalogues and keep manual bending values available.

- Research public manufacturer tooling/press-force charts, starting with the
  [TRUMPF tooling catalogue](https://www.trumpf.com/filestorage/TRUMPF_Master/Products/Services/01_brochures/TRUMPF-bending-tools-catalog-EN.pdf)
  and [tooling manual](https://www.trumpf.com/filestorage/TRUMPF_Master/Products/Services/Bending_tools/Manuals/TRUMPF-bending-tools-manual-EN.pdf).
  The shipped starter openings use Wilson Tool's public B332F air-bending chart;
  [verification and provenance](verification/20261201-bending-starter-presets.md)
  record the 96 editable estimates and their scope. Do not equate a press-force entry with an adequate
  machine/tool load rating for every bend length and material.
- Seed fully editable technological groups, thicknesses and named dies, with
  die opening V, inside radius Ri and K. Allow additional groups and tools.
- The customer's corrected proposed starting values are construction steel
  K=0.44, stainless steel K=0.25, aluminium K=0.60, and Ri=sheet thickness.
  The current CAD neutral-axis convention and editable import were verified;
  these are user-suggested starting values, not manufacturer calibration data.
  Clearly distinguish sourced tooling dimensions from unverified process values.
- Review existing model-linked bend/tool title-block fields and flat-pattern
  bend-axis notes (direction, angle, radius and tool). Reuse those contracts,
  extending only missing behavior with complete localization and verification.

## Follow-up after gear work: Fillet and Chamfer

On 2026-11-30 the user requested investigation of the Fillet and Chamfer in
`HZRTJRJZW.prtz`, illustrated by
`codex-clipboard-29048519-0413-4fe9-991e-9b32805a6eca.png`. Locate the saved native
document and preserve a copy before investigating. The screenshot records the
reported result but does not establish whether the defect is in the input,
ZIMA operation preparation or the OCCT result. Reproduce the exact operation,
check geometric distances, continuity, end treatment, reference identity and
repeatable regeneration, then assess a ZIMA-owned geometric construction where
justified. Preserve the working shared contracts and compare correctness and
complete-operation timings. This is queued after gear work; no kernel
replacement or correction is claimed to be implemented.

On 2026-12-01 the user reconfirmed this investigation as the immediate next task
after publishing the helical/bending Windows release 2026120101. It must not
delay that release. Directory metadata presets/prototypes remain queued behind
this investigation.
