# Native work examples and File Manager verification

## Scope

The first permanent example lives under the existing Guides factory source:
`www/0300-documentation/work-examples/01-FAN`. It contains two independent native
Parts, editable construction history, model-only viewer images, and HTML guides
in Czech, English, German, French and Russian. There is no new sidebar source.
The website output manifest includes the models and images for ordinary packaging.
The examples and the user's gallery screenshot were subsequently published on
2026-12-01; see `20261201-fan-gallery.md`. No release package was published.

`cpp/tools/create_fan_example.cpp` authors the models through existing native
workspace operations. It does not modify the kernel, Sketcher, placement solver,
document format, or required persistence contracts. Its `--verify` mode tests the
delivered native files, rather than recreating different fixtures for the tests.
`--capture` renders the saved native geometry; it does not author geometry.

## Authored geometry

- `01-blade.prtz`: nine-section native Blend and symmetric annular subtractive
  Extrusion. Degree-five Bezier sides encode chord, camber, thickness, twist and
  sweep at each station. Sections span R310 to R1560; the exact coaxial cylindrical
  cut limits the finished blade to R1500.
- `02-fan.prtz`: the same blade definition, twenty-blade circular Pattern about Y,
  a revolved cone and cylindrical hub, a projected Sketch splitting the cone face,
  a native R120 Fillet at the cone/hub junction, and a separate revolved shaft.
  The finished model has 22 solids and six ordinary history containers, with the
  Pattern represented by the native Body history graph.
- The hub diameter is 710 mm. Its cylindrical portion contains the complete root
  cap: every Bezier control pole lies inside the finite cylinder after filleting,
  so the convex-hull property proves containment of both authored root curves.
- Shaft shoulder, main shaft and end journal diameters are 420, 290 and 250 mm.
  Chamfered transitions belong to the shaft's native Revolution profile.
- The white spiral is a real projected face partition with persisted face colors.
  It is classified against the exact authored planar footprint, without using
  display triangles as geometric definitions. Other styles are a blue spinner
  and metallic blade/shaft finish.

The recipe deliberately places Fillet after Projection Split. Projection onto
the previously filleted cone failed with "Projection could not retain the target
parameter curve" in the attempted reverse order. An earlier curved spinner also
encountered this limitation. Neither failing variant is delivered; this work does
not claim to repair that separate projection limitation.

## Checks

The native verifier checks valid BRep, positive adaptively integrated volume,
expected solid counts, absence of unresolved history, cache/save/reopen and cold
regeneration equivalence. The volume tolerance is relative 1e-7, with adaptive
integration requested at 1e-9 and estimated integration error below 1e-7.

Blade tips have two patches per blade from the symmetric cut. All 40 final patches
lie on the same analytic R1500 cylinder, with radius/axis position tolerance
1e-7 mm and axis-direction tolerance 1e-10. Hub and shaft cylinders are checked
against their exact radii. The R120 torus is checked against the independently
derived cone/cylinder tangency equations: major radius 235 mm and center
`y = -100 + 120*tan(atan2(355,875)/2)` on the Y axis.

The author checks Fillet creation Undo/Redo and the retained native edge reference.
The verifier performs three successive blade-section offset edits (+12, -7, 0 mm),
checks the resolved datum offset and unchanged profile identities, and runs
Undo/Redo after each edit. Both examples coexist in one Workspace with different
document identities. Every persisted spiral color reference must still exist
after a cold regeneration. Appearance changes must not calculate geometry.

The focused File Manager GUI test navigates the existing factory source, checks
all five actual HTML languages and opens both Parts through the Files callback.
The desktop application was also used to inspect the native model and its Tree.
Viewer screenshots come from the native MeshView, without AI-generated geometry.

The drawing thumbnail change uses the same-directory, same-basename Part preview
before the Drawing's own preview. Tests cover configured Part images, stale
Drawing images, missing Part preview fallback, all five languages and live
Light/Dark/Light changes.

Earlier completed Windows Release checks:

| Check | Result |
| --- | --- |
| `zima_file_manager_ui` | Passed, 79.39 s |
| `zima_cpp_file_manager_workspace_ui_contract` | Passed, 11.46 s |
| `zima_cpp_translations_contract` | Passed, 28.06 s |
| Final `zima_work_examples_native` | Passed, 61.82 s |
| Final `zima_work_examples_file_manager_ui` | Passed, 2.48 s |
| `www/build.py` and `www/check.py` | Passed; 821 HTML pages, 17,411 local references, five languages, 1,997 public files |
| `git diff --check` | Passed |

Final native/example-page checks and measured cold regeneration are recorded in
`build/verification/fan-fillet.log`, `fan-fillet-tests.log` and `fan-website.log`.
During final authoring, cold regeneration took 2.3995 s for the single blade and
42.0760 s for the complete fan. Their adaptively integrated volumes were
13,253,310.9743 and 615,958,257.3855 cubic millimetres respectively. Timings are
observations on this Windows workstation, not a speedup claim.

## Localization and verification limits

All new guide prose and directory labels have all five supported languages.
English feature names are authored model content. Model-only images contain no
localized interface annotations. No new application translation key is required.

Linux was not executed. Native model editing and persistence were checked, but
interactive Sketch point dragging and the full Sketcher dimension matrix were
not exercised: the Sketcher implementation is unchanged. The final Fillet was
authored through the native command host, not confirmed by mouse in its dialog.
No animation, modeling Trail, video export or aircraft wing was implemented.
Trail is explicitly queued in `ROADMAP.md`. Directory prototypes and metadata
presets were completed later in this task; their separate evidence is in
`20261201-placement-prototypes-and-workshop.md`.

## Additional command examples

`02-COMMANDS` now contains nine editable native Parts: three extrusion variants,
constant and variable Fillet, Chamfer, a curved Sweep, a three-section Blend,
and a General Surface bowl with two crossing interior guides. The bowl has a
100 x 80 mm elliptical perimeter and 15 mm depth. It is an intentional surface,
without material thickness; its measured area is 6,959.02 mm2.

`cpp/tools/create_command_examples.cpp` authors and verifies these native
definitions. All nine passed valid BRep, positive volume or surface area,
native save/reopen, cold regeneration, an actual parameter edit and Undo/Redo
(`build/verification/command-examples-nine-final.log`). The File Manager GUI
opened all eleven Parts (nine command examples and two fan Parts) from the
Guides source and checked the corresponding pages in all five languages
(`build/verification/work-examples-nine-ui.log`). Native preview capture is
separate from authoring and never replaces an editable model.

## Original Fillet/Chamfer fixture

The user supplied `CUBES-FILLETS.prtz` from the ZE-CAD working directory and
explicitly requested its inclusion. The native file was copied byte-for-byte
to `www/0300-documentation/command-fillet/CUBES-FILLETS.prtz`; the source was not modified. Both copies
initially had SHA-256 `660b9db794a1a04c3d65f8193619231400b7ecbc4ab5df3946bf7f20d3625d34`.
The complete authored history is retained. The isolated copy passed reopening,
cold regeneration, a change to the final operation, Undo/Redo and reopening
the edited definition (`build/verification/cubes-example/verify.out.log`).
The user subsequently saved two further Fillets and a subtractive Extrusion.
That newer source was copied and passed the same native checks in isolation
(`build/verification/cubes-latest/capture.out.log`). The delivered snapshot has
SHA-256 `f3091498cd52e09664dd608ec7b797c857e8896b957897ebe61b6c0b26a9b4bb`.
The canonical model lives directly in the Fillet guide, as subsequently requested
by the user. Five localized Fillet pages and the examples gallery link to that
same file; the File Manager Parts tab does not require a second native copy.
The preview was captured from the verified native model. The combined File
Manager GUI check opened all twelve Parts (nine command examples, two fan Parts
and this Fillet fixture) and verified the guide pages in all five languages.
It passed in 10.68 seconds (`build/verification/work-examples-twelve-ui.log`).
Website validation passed for 2,024 public files, 826 HTML pages and 17,651 local
references (`build/verification/work-examples-twelve-website.log`).

## Cleanup evidence

The authorized cleanup removed 701 obsolete entries, reclaiming 28,707,082,240
bytes (26.74 GiB). Release `2026120101` and the protected-file hashes were retained.
Evidence is in `build/cleanup-20261201/result.json`. An additional attempt to remove
stale executable copies from the active build was rejected by automatic approval
review; those copies remain. No protected project files were removed.
