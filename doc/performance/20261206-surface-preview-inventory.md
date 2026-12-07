# Surface preview inventory and Assembly parameter dimensions

## Scope and cause

Projection and Wrap use the current display packet to prepare their disposable
preview. Repeated triangle tags were performing a balanced-tree lookup for the
same face. Wrap then rebuilt that complete inventory for each chart's support
continuation. This work does not resolve a new native reference or calculate
material. The representative ZE0064 Assembly exposes its cost even before the
owned profile contains a drawable curve.

The inventory now skips repeated consecutive identity searches while retaining
the first current tag and recovering native metadata from the same exact
identity. Interleaved packets still use the identity index. Metadata that first
appears after an empty original tag remains available. A prepared current face
list is reused only within the same Wrap preview call; no persistent cache or
new invalidation contract is introduced. Historical faces cannot extend the
current target domain. Surface equations, tolerances, continuation adjacency,
occurrence identity and output calculation remain unchanged.

Wrap reference entry applies the same run-local identity shortcut before
allocating keys/classifying repeated display tags. The set still includes native
original supports required by Boolean ancestry, and the per-occurrence ancestry
check remains unchanged. This is rebuilt from the current input for each entry;
no cached eligibility can survive a source change.

The full-scene GUI oracle also exposed a separate dimension-publication defect:
an Assembly Projection/Wrap lost its placement dimension after its retained
scene was invalidated. Assembly drafts now use the same command-owned parameter
overlay in both cases. The Part construction layer and placement equations are
unchanged.

## Recorded baseline

Windows release build, Ultra 9 285HX / RTX PRO 5000 Blackwell, isolated private
ZE0064 copy, serial execution. Log directory:
`build/drawing-sheet-20261204/`.

`assembly-commands-root-1796545812271889800` passed in 60.27 s. This ordinary run
includes real target entry, hover, confirmation, independent inspection, three
numeric placement edits and Cancel for both Assembly commands. It checks exact
material, unchanged document state and zero Body calculation. It has an empty
owned profile, so it is not evidence of authored-curve correctness.

| Complete action, baseline | Projection | Wrap |
| --- | ---: | ---: |
| Open | 727.90 ms | 570.08 ms |
| Target confirmation | 739.51 ms | 1330.89 ms |
| Three numeric edits | 665.71–682.22 ms | 1273.96–1563.96 ms |
| Cancel | 215.67 ms | 223.10 ms |

After the inventory and entry changes,
`assembly-commands-root-1796546289307210200` passes in 55.97 s. GUI SHA-256:
`5ca280a48ddefdfe536d8d1ef28912c5f7969be45e7512e6ab1f0fdd20942040`.

| Complete action, candidate | Projection | Wrap |
| --- | ---: | ---: |
| Open | 708.70 ms | 584.11 ms |
| Target confirmation | 371.49 ms | 516.85 ms |
| Three numeric edits | 317.62–365.19 ms | 503.49–528.08 ms |
| Cancel | 218.17 ms | 263.64 ms |

Wrap target-entry arming changed from 1775.08 ms to 974.17 ms. These are one serial
ordinary baseline and one candidate sample on the same fixture, not a universal
speedup. No improvement is claimed for opening or Cancel. There are zero scene
publications, GPU uploads, adjacency rebuilds and Body calculations in these
measured interactions. The owned profile remains empty in this large-data run.

The native frame-resolution portion measured approximately 0.1–0.2 ms. Wrap
wire preparation consumed 1.20–1.48 s; it was the remaining dominant repeated
work. Do not equate complete-action timing with the isolated mathematical solve.

## Verification status

Before the inventory optimization, the complete-scene root oracle passed in
135.73 s (`assembly-commands-root-1796545641006723000`). Both commands retained
their one placement dimension, and all ten full-reference work-plane comparisons
passed. The oracle deliberately invalidates/rebuilds the whole scene; its timing
is diagnostic and is not ordinary Cancel latency.

A new native inventory matrix compares all identity and metadata fields against
an independent linear implementation for grouped/interleaved triangles, sparse
metadata, occurrence filters, changed supports and removed current faces. The
existing native chained Wrap and Projection gates and authored Assembly GUI
contract cover nonempty curves and exact output. All four pass in 13.22 s:
`build/verification/toyota-step-20261205/surface-inventory-native-gui.log`.
That run predates the final Wrap entry shortcut and added small-GUI dimension
regression. Both final authored Assembly gates pass in 6.93 s
(`surface-preview-final-gui.log`), including retained/invalidation placement
dimensions and real face selection. The five-language translation contract
passes in 20.82 s (`surface-preview-localization.log`).

The final nested-Assembly full-scene oracle passes:
`assembly-commands-assembly-1796546498003997700`. Both commands retain the same
dimension and all ten full-reference work-plane comparisons pass. Exact material
and document state after Cancel are unchanged, with zero Body calculations.
The helper took 153.58 s, including full scene rebuilding and teardown; this is
not an ordinary interaction measurement. Translation verification began during
the final process teardown, after the measured GUI actions had completed.

Localization review: no user-visible strings changed. Linux execution has not
been performed.

## Local delivery

The final GUI/CLI are installed in the normal development runtime. All 224 DLLs
match, installed modeling/pending-wire smoke passes in 6.26 s, and the installed
CLI `documents` command passes. Launcher and user configuration hashes are
unchanged. Both previous executables are backed up. Receipt:
`build/verification/toyota-step-20261205/local-delivery-surface-preview/manifest.json`.
GUI SHA-256: `adce9c90bfc78f03c7c1cf60bca4f09011c534f8a4434c41a72a536a4af0d4d5`.
CLI SHA-256: `b638c363e9122197d5e43dce0aaeea35e4625567581abac458473c4dabf95971`.
This local build includes the already verified Bend widths, downstream rigid
material and nested Sections. It is not a new commit or public Windows release.
