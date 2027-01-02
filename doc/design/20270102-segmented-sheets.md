# Segmented sheets in an Assembly

**Status** — The solid boundary and optional range are agreed. The command will require agreement on the
Assembly and generated Part storage contract before implementation.

## One definition, individual Parts

Start **Segmented sheets** in an active Assembly. Pick a solid from a
Skeleton or a reference Body. Keep the source read-only. Place one container
using the standard reference controls. Sketch an open line and arc chain at
any position on its plane. Use the existing free Sheet Profile editor.

Keep three choices independent.

1. **Thickness** places the sheet on the first side, second side or equally
   on both sides of the sketch. Enter total thickness or inherit it.
2. **Width** extends the Profile along the sketch normal. Use its existing
   side, symmetric and Up-to options. A symmetric width of 10 mm on each
   side gives a 20 mm wide blank.
3. **Repeat** positions copies along the plane normal. Specify pitch and
   counts on either side of the seed, or fill the reference bounds. Show the
   total count and the gap between adjacent blanks. Count the seed once.
   Warn about overlaps and identify the affected pair before confirmation.

Example — A centered 2 mm thick Profile with 10 mm width per side, 22 mm
pitch, two preceding stations and three following stations gives six blanks
at −44, −22, 0, 22, 44 and 66 mm. The gap is 2 mm. Changing thickness
alone leaves those stations in place.

## Boundaries and station spacing

Select one closed solid in the Skeleton. The solid sets the default extent
and the exact trimming boundary. Include concavities, internal cavities and
holes. Reject open shells, missing or ambiguous solids before creating files.
With an existing Profile and pitch, no other boundary selection is required.

For a shorter run, enable **From / To**. Pick two planes or planar faces
perpendicular to the repeat direction. Use their supporting planes as
limits, regardless of face size. Show both limits in the preview and keep
only the portion of the solid between them. Reject coincident, reversed or
inclined limits with a repairable reference error. Keep the seed plane
fixed, even if it is outside those limits. A change to either limit must
not shift the pitch grid or rename the remaining stations.

Measure signed distances from the seed plane along its unit normal.
Project the exact solid onto this axis and intersect that interval with
the optional range to get [L, U]. At positive pitch p, station i translates
the seed by i p. A seed spanning [a, b] along this axis can contribute
material only when b + i p > L and a + i p < U. For constant width the
first candidate is floor((L − b) / p) + 1 and the last is
ceil((U − a) / p) − 1. Restrict those signed indices to the chosen
directions and optional counts. For varying Up-to widths, bound all
possible blanks conservatively and resolve each actual width separately.
Allow geometric tolerance at candidate boundaries. Only a positive-volume
result after the exact trim produces a Part. Tangential contact alone is
empty. A hole can remove an intermediate station without renumbering
any of the others.

Show the retained width and remaining material at each end. For example,
a 20 mm wide symmetric seed at 22 mm pitch in a prism spanning [−38, 51]
gives indices −2 through 2. Their widths are 4, 20, 20, 20 and 17 mm.
Moving the lower limit to −34 removes the first station by tangency. The
next one stays at −22 mm. Keep a partial width when it produces a valid
blank. A cut through the material thickness follows the selected trimming
mode below. Flag any loss of constant thickness before manufacturing.

## Trim at each station

**Sheet Cut** makes an edge normal to the local sheet. A normal cut cannot
match both skins of a sloping boundary exactly. For a fit inside the solid,
retain only material lines that fit over the **entire thickness**. At a Bend
use radial lines between the actual inner and outer radii. Include interior
extrema and holes, even where both skins happen to be inside. Show the
clearance to the original envelope. Keep a developable result and check the
flat pattern. Use this mode first for blanks cut before bending.

**Standard trim** intersects the actual blank with the solid. It follows
the local slope, so the contours on opposite skins can differ. Check the
result separately for unfolding and sheet manufacturing. Never label an
unsupported bevel as an ordinary normal cut. A planar sloping boundary
with a 1 mm lateral change across 2 mm thickness must give two different
skin contours here and one common inner contour in Sheet Cut.

## Preview, confirmation and edits

- Preview the seed and station outlines as wires. Highlight one station for
  detailed inspection. Keep the displayed mesh out of the trimming kernel.
  Show empty, disconnected and invalid results separately. An empty station
  produces no file. Require a decision before splitting disconnected islands.
- On OK, calculate each affected station from its own placed blank and the
  exact source. Stage the complete set before publishing any result. Reject
  file collisions. Cancel and unchanged OK do not write files or add Undo.
- Store native Parts beside the Assembly and group their occurrences under
  one numbered Tree item. Use persistent station IDs separate from row
  numbers and filenames. Preserve IDs and user renames when changing pitch,
  counts or the Skeleton. Do not delete files for removed stations.
- Regenerate explicitly from the current source, including unsaved edits.
  Keep the last usable frames and flag broken references for repair. Never
  recalculate on tab switches. Detach leaves the same files in place. A
  detached Profile can be exploded into ordinary Flats and Bends.

## Acceptance cases

Use a straight prism, a wedge, a twisted waisted solid with a hole, and a
Profile with opposite turns. Check station positions, thickness, containment,
gaps, unfolded contours, stable identities after renames, source immutability,
failure recovery, Undo/Redo and reopening with the source unavailable. Time
the preview, first confirmation, unchanged OK and a single-station edit.
