# Windows 2026120701 release scope and acceptance

Status: local implementation and focused checks completed; committed Windows
candidate build, signing and public acceptance remain pending. This document
does not claim that a distributable is ready or published.

## Included behavior

- Assembly source sharing, bounded source loading, visible-reference filtering,
  retained editing scenes and selective physical analysis on Save. On the
  representative large Assembly, changed Save takes 2.303 s, unchanged Save
  0.182 s and reopen 28.898 s. These are warm local measurements. Save performs
  no geometry calculation or material/GPU publication and does not rewrite
  unchanged source Parts. See `../performance/20261206-assembly-sketch-save.md`.
- Cross-Part placement references, linked Sketch inputs and optional per-side
  Revolution axis references, with exact source/occurrence identity, cycle
  rejection, retained frames after reference loss and editable independent Sketch
  copies. Arc reference points remain selectable without permanent markers.
- Internal component browser with HTML preview, corrected anchored layout,
  selection/view icons and scoped Assembly Show all. Pattern exclusion and
  active-Part FEM received additional GUI regression checks.
- Stock categories, padded filenames, symbols, CAD metadata and thumbnails;
  wood/OSB/EPS/XPS materials and embedded surface textures. Guarded in-Assembly
  Appearance Undo/Redo retains the material scene when its exact inputs match.
- Verified Sketch coordinate edit/drag corrections and demanded Sheet boundaries
  with reuse of independent exact Sheet tools. Current factory native assets and
  start templates are included with the approved format changes.

## Evidence and remaining release gates

The development handoff links the finite native/GUI matrices, including source
loss/repair, Undo/Redo, five-language controls, templates and independent geometry
equations. Final factory regression passes all 1,705 assets and native readbacks;
all 137 reference Drawings pass explicit regeneration, Save As and reopen with
783 Drawing dimensions and 30 model dimensions. Stock metadata/thumbnail audits
pass for 450 models. No exhaustive coverage or native Linux verification is claimed.

Build the selected committed source in a fresh short Windows staging directory,
using the repository packaging scripts, pinned Qt/OCCT/Gmsh and mandatory native
and GUI gates. Validate packaged identity, native dependencies, factory files,
safe archive extraction, calculation/save/reopen, PDF/JPEG, GUI and updater
behavior before signing and publishing. Preserve personal configuration and the
normal root development launcher. Stage only explicitly selected paths; exclude
private browser data, user downloads, project originals and backups.

## Separate follow-up work

The historical Toyota project has an isolated current-format copy that opens
and regenerates, but its Skeleton geometry still differs from the original.
No protected original is replaced; see `20261206-toyota-recovery.md`.
Further optimization of the exceptional large imported Toyota STEP is deferred
by the user: the last complete Cut/first Save measured 31.934/89.042 s.
After this Windows release, begin the agreed four-bar mechanism implementation
and independent examples in `../ASSEMBLY_MECHANISMS.md`.
