# Manual mechanism workspace verification — 2026-12-07

## Implemented scope

The Assembly's Mechanisms application now exposes **Manual mechanism control**.
One shared internal `PropertiesSubWindow` lists existing native planar definitions
by their stable IDs and displays authored names. **Prepare motion** resolves the
current exact native inputs, prepares visible occurrence slots once and installs
light-green guides with a purple control. A drag updates transient rigid poses;
it does not alter construction placements or create an Undo transaction.

**Construction position** restores the initial pose. Escape during a drag restores
the drag-start checkpoint. Shared middle-button double-click OK, Cancel and closing
the dialog retire the controls and return to construction presentation. The dialog
has no intermediate Apply transaction. Source/View replacement retires preparation;
repreparation is explicit. Changing a nested editing/display context requires
closing and reopening the command so its parent frame cannot become stale.

The selected definition belongs to the immediate active Assembly. Its motion is
composed into the displayed occurrence frame, including a rotated/transformed
subassembly. Other occurrences of the same source remain passive. Hidden members
continue to participate in native equations without receiving visible slots.
Visible source paths are indexed once during preparation rather than scanned for
each member on every drag. Ordinary placement and reference-entry contracts are
unchanged.

The current manual interaction requires a drive with one grounded support. A
drive between two moving members receives a localized explanation before View
preparation; its native definition is retained unchanged. At least one member
must have visible material, ordinary wires or a wrapped surface image. A purely
point-based skeleton is not currently a displayed manual mechanism.

## Verification

The actual Assembly workspace verification covers all five application languages:
Czech, English, German, French and Russian. Each language exercises a root
four-bar, the same native source inside a rotated/translated subassembly with a
passive repeated occurrence, and a slider with limits at 5 and 25 mm.

For all 15 cases the checks use the real toolbar and View mouse/key events:

- Shared internal parent/window style, parent bounds and top-anchored resizing.
- Explicit preparation, material/control motion and Light/Dark/Light appearance.
- Construction reset, Escape, middle-button double-click OK and Cancel.
- Source scene replacement during a drag, stale-control retirement and explicit
  repreparation.
- Unchanged native serialized definition, document/history state and material
  calculation counter; no source vertex-buffer reupload during motion or closure.
- Limited-slider rejection feedback and localized status messages.

Five additional cases reject a drive between moving members without changing the
document. An Assembly with no definition disables Prepare and displays a localized
explanation. The existing Assembly/Mechanisms mode, nested ownership, history,
Tree ordering and native-save checks remain part of the same regression.

All workspace and localization checks passed in
`build/verification/manual-mechanism-workspace-1207-d/results.json` (55.001 s and
21.554 s respectively). The subsequent instrumentation-only run also passed:
`build/verification/manual-mechanism-workspace-1207-e/results.json` (80.893 s).
The final dispatch/frame timing run passed in
`build/verification/manual-mechanism-workspace-1207-f/results.json` (90.939 s),
following `build/verification/manual-mechanism-workspace-build-1207-f.log`.
Builds and tests run serially, after executable/DLL copying completes.

The production renderer's separate 410-frame native raster oracle, actual control
event matrix and ordinary source-wire selection regression are recorded in
`doc/verification/20261207-production-motion-view.md`. Native equations,
branch/reference identity, persistence and Undo/Redo foundations remain covered
by the linked native adapter/input reports; the workspace tests do not replace
those mathematical checks.

Actual Czech Light and Dark workspace captures were visually inspected. The Dark
capture is `build/verification/manual-mechanism-workspace-1207-e/work/manual-motion-cs-dark.png`.
These are application screenshots, not UI mockups.

## Measurements and delivery

Across the 15 workspace cases, 795 move-to-frame samples include real event
dispatch, solver/matrix/status updates, event processing and synchronous frame
readback. Per-case p50 ranges from 33.28 to 33.67 ms; p95 ranges from 52.91 to
56.75 ms. First preparation through frame readback takes 37.69 to 51.76 ms.

A separate boundary inside those events records 720 samples of synchronous
dispatch, including the native solve, guide/status change and pose publication:
per-case p50 is 0.0583 to 0.0774 ms and p95 is 0.0817 to 0.1255 ms. Most elapsed
time in this test therefore lies after synchronous input handling, in event
processing/rendering/readback. This is not a measurement of GPU work alone or
OS presentation. No speedup against an earlier workspace command is claimed.

The verified GUI was installed at the unchanged development launcher target,
`build/cpp-windows-release/zima-cad-cpp.exe`, with SHA-256
`91597493e336bc464f4331dc851c7187a33fe87ff8b0aae07ad193b0bbc2c303`.
The final workspace test ran this exact candidate before copying. The installed
executable then passed the native Assembly/tangency GUI smoke check in 32.939 s.
All 224 candidate runtime DLLs matched the installed runtime. The previous GUI
was backed up with a verified hash and rollback handling before replacement.

Receipt and backup:
`build/verification/postrelease-manual-mechanism-delivery-20261207/receipt.json`.
The root launcher, user configuration, start templates and existing CLI were
verified unchanged. No public release or push was performed.

## Remaining work and limits

- GUI creation/editing of mechanism definitions, adopted-row Use/Release/Restore,
  and screw/gear/belt/chain coupling authoring are not implemented by this change.
- Spatial mechanisms, arbitrary robot dragging, drives between two moving members,
  player/dynamics and flexible Part deformation remain outside this manual UI.
- Performance evidence uses small generated native assemblies, not representative
  large user assemblies. Frame readback is not OS presentation latency.
- Windows is verified; Linux verification remains outstanding. The implementation
  is shared C++ without a platform-specific modeling path.
- No native format, template, protected placement solver or original user model
  changes are required. The normal root `zima-cad.bat` launch path is retained.
