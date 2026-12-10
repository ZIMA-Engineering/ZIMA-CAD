# Windows 2026120401 release scope and acceptance

Status: preparing the committed Windows candidate. This is not a publication
receipt. The user explicitly requested this release on December 4, retaining
ordinary Sketch Fillets as independent arcs and deferring provenance.

## Included behavior

- Drawing annotation rectangle selection and atomic Delete/Undo, cropped detail
  placement previews, associative source updates and corrected camera handedness.
- Distinct Sketch Profile, Construction and Centerline roles, stroke icons and
  batch context actions; mixed-role Fillet creation remains rejected.
- Sweep station labels and cyan points, retained owned profiles after path edits,
  and profile-frame regression coverage. The intermittent reported Sketch jump
  remains unreproduced; do not describe it as a confirmed repaired defect.
- Gear rotation axes, Bend and Sheet Revolution attachment anchors, native point
  Up To targets, Skeleton references and a skippable reference repair guide.
- Assembly retained-tab display, source/index reuse, command lifecycle work,
  nested activation, Sketch selection and guarded direct-drag Undo/Redo reuse.
  Descendant edits invalidate physical analysis instead of publishing stale mass
  or volume. Explicit Assembly regeneration remains separate from display.
- Import and placement icons, elapsed operation time, updated factory assets,
  examples and shared localized guides.

Finite verification and measured limits are recorded in the linked development
handoff and its individual records. Direct top-level component-drag Undo/Redo
measured a paired median 8,253.57 to 235.046 ms with exact geometry and references,
at about 3 GB extra peak memory for one retained scene. Initial drag and source
Hole refresh still take roughly 14–17 seconds in the large fixture; no blanket
one-second command guarantee is made.

## Deferred work

Ordinary Fillet provenance/support restoration, expanded Sheet Revolution end
profiles, complete Hypoid product geometry, ordinary external-Part Up To policy,
further Assembly performance work and the airplane example are deferred. The
current shared C++ implementation and OCCT 8.0.1 pin serve both platforms;
execution and packaging on Linux remain unverified here.

## Release gates

Use the repository committed-source Windows builder and its mandatory sheet
branch, FEM, Sketch toolbar, Spline and gear gates. Additionally verify affected
Sketch roles/Fillet, Sweep, Drawing selection/detail/associativity, native source
and persistence, reference repair and activation behavior. Validate localization
in all five catalogs. The packaged runtime must load the committed factory
library and pass native calculation, save/reopen, PDF/JPEG, GUI and updater
identity checks before signing and publication. Record final results separately.

Personal configuration, private browser data, protected production-project
originals and verified backups are not release input. The root development
`zima-cad.bat` remains the normal entry point for the updated local build.
