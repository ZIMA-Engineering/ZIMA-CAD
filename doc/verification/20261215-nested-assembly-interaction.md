# Nested Assembly interaction

## Scope and reproducibility

Windows Release with Qt on a private Windows desktop. The private test project has a top Assembly, 28 subassemblies and 234 Parts. Its initial display has 1,570,767 triangles. Use disposable copies with all native dependencies. Neither the fixture nor the user's working files are in the test sources.

Run the desktop executable with `--verify-startup`, `ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE` set to the copied root, and the relevant gates in `assembly_navigation_ui_verification.cpp` and `assembly_reference_entry_performance.inc`. The selection uses exact native occurrence paths. Times below are individual wall-clock observations in milliseconds on a shared workstation. The normal View gate drains queued work, requests a further paint, waits for frameSwapped and finishes GPU work. Desktop load, cache state and viewport size affect these numbers.

## Behavior

- In-place activation keeps newly loaded editable sources in the background. Explicit Open exposes the document. An existing visible tab stays available. A hidden edited source remains part of the owning Assembly's save and close checks through intermediate closed subassemblies.
- A private profile can retain the displayed input, the Tree and prepared Properties controls while their source identities, publications and command state still match. A changed input falls back to the ordinary path. The model still owns the Sketch. Passive occurrences include visible independent Sketch wires.
- Component entry continues to solve the native equations. A stationary preview can change only the transient coordinates. A rigid translation must establish ownership of both display and reference vertices, including unused samples. Conflicting ownership, unsupported annotations and non-translational changes fall back to ordinary publication.
- Assembly Save snapshots the current native model sources without copying Undo histories or Drawing tabs. The worker retains the usual native cache evidence and refreshes the isolated graph. Drawing preparation keeps its separate byte-evidence requirement.
- A display-only figure can offer its occurrence in an Assembly and its import feature in a Part. Its display triangles do not define CAD references.

## Sketch and activation

Use `ZIMA_VERIFY_FEATURE_MODELING_RETURN` on a nested Part. The initial Extrusion return was 6,068 ms with one mesh publication and one upload. That run isolated the original slow transition, not a complete passing command run. After the changes both actual Modeling commands passed their face picks, profile drawing and Cancel checks. No extra source refresh, base publication, upload or material evaluation took place on either warm return.

| Operation | First measured warm run | Repeat | First swap showing Properties on repeat |
| --- | ---: | ---: | ---: |
| Extrusion | 191 | 188 | 129 |
| Revolution | 199 | 185 | 129 |
| Standalone Sketch feature in a Part | 318 | 244 | 185 |

A further run under concurrent test load presented the dialog after 153 ms for Extrusion and 146 ms for Revolution. The complete gates including the extra frame took 224 and 218 ms respectively. The forced cold Tree recovery path, exercised separately by clearing the retained Tree, took 510–910 ms. No hard real-time guarantee is implied. The independent Sketch check picked a reference, drew a rectangle, committed the Sketch, checked Undo and Redo and switched through the parent, root and original occurrence. It checked the native profile and the passive display. Tests of a hidden edited source also check save and close across five intermediate levels.

Two Part activations took 337 and 346 ms. Two Assembly activations took 292 and 252 ms. Each retained the top-level display without an additional material publication. Explicit Open promoted a background source and later activation preserved the visible tab.

The changes cover the command and presentation lifecycle. They do not change the dimension solver, authored geometry, native format or shared container placement. The native Sketch dimension and contour drag tests ran. The full cross-product of dimension kinds, driving and reference modes, locks, support order, contact sides, orientations, repeated edits, mouse drags and trims was not rerun for these presentation changes. The tested GUI profiles are not evidence of exhaustive Sketch constraint coverage.

## Insertion, selection and Save

Use `ZIMA_VERIFY_COMPONENT_INSERT_REFERENCES` with an isolated native figure Part, `ZIMA_VERIFY_INSERT_ACCEPT` and optionally `ZIMA_VERIFY_INSERT_PARENT`. The table sums the measured command steps, excluding operator think time, fixture loading and independent oracle calculations. A step ends with the normal frame gate. These are sample runs. Some ran alongside correctness tests.

| Owner and build | Stage and open | Six plane picks, range per pick | OK | Sum including six field activations |
| --- | ---: | ---: | ---: | ---: |
| Root, before | 5,617 | 2,167–3,522 | 3,268 | 28,472 |
| Root, after | 3,440 | 402–1,904 | 981 | 9,785 |
| Active subassembly, before | 10,038 | 3,184–3,997 | 4,670 | 36,867 |
| Active subassembly, after | 4,398 | 442–1,139 | 1,979 | 11,106 |

The six picks changed from six base publications and six full GPU uploads to three translated publications and zero full uploads. OK reuses only a verified staged presentation. The additional final check covers the root and a single active subassembly level. Deeper insertion still has a conservative full publication path. Source replacement, unsupported annotations and changes to other occurrences also keep the ordinary path. The earlier reference-oracle runs include extra memory pressure and are not timing gates.

Both root and nested runs with `ZIMA_VERIFY_COMPONENT_INSERT_RETAIN_SCENE` compared against separately calculated native placement equations, fresh material triangles and exact references. The coordinate tolerance was 1e-8 mm. Maximum observed reference-coordinate difference was 1.25e-18 mm. Topology, supports and identities matched. An initial nested check also found a redundant scene build for labels. Reusing the prepared local reference packet removed it and the same check passed on rerun.

`ZIMA_VERIFY_INSERT_FIGURE_HOVER` exercised a real View mouse move, preview outline, right-click cycle, left-click confirmation and Tree path in both contexts. The revision was unchanged. Joint manipulation and a head-following camera remain in the roadmap.

`ZIMA_VERIFY_INSERT_SAVE` is restricted to copies under `build/verification`. The test loaded the saved root and checked the source ID, placement and all three references. It also checked the clean revision, unchanged resave and a second save with a modified source name. The last case tests dirty source propagation, not a complete pose-edit session.

| Scenario | First save | Unchanged resave | Changed source |
| --- | ---: | ---: | ---: |
| No Files tab, before | 913 | 140 | — |
| No Files tab, with current sources | 430 | 136 | 299 |
| Files tab and working-directory change, before tab optimization | 1,217 | 283 | 617 |
| Same context, deferred list refresh | 683 | 137 | 395 |
| Same context, repeat | 851 | 163 | 552 |
| Files tab already in the current working directory | 573 | 134 | 484 |

A trial that discarded ordinary cached sources took 9,740 ms and was rejected. The working version keeps the ordinary Assembly cache and checks freshness on refresh. Hidden Files tabs coalesce pending directory changes and clear them on any real list refresh. All three updated Files runs checked the saved image and the preview icon when returning to the tab.

## Checks

All 15 focused native and catalog checks passed, including component source publication, activation, current and nested saves, placement, viewer selection, Drawing source preparation, Sketch dimensions and drag. No translated UI string was introduced or changed. These runs used Windows only. Linux and a full regression run of the application remain unverified.

## Command inventory

These earlier diagnostic runs used the same large fixture, with `ZIMA_VERIFY_ASSEMBLY_ALL_COMMANDS`, `ZIMA_VERIFY_ASSEMBLY_COMMANDS`, `ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT` and the command groups below. The owned Sketch groups repeat a subset with Sketch entry and drawing enabled. Each accepted run checked the document state and displayed material after Cancel and verified that no body calculation occurred. Inputs include the intermediate actions actually exercised, such as repeated coordinate changes or drawing a profile. Publication and upload counts are totals across each row. A dash means the trial did not perform that step.

The matrix covers 65 Part and 14 Assembly command openings plus eight repeated owned Sketch cases. It does not certify every possible definition, reference combination, OK path or failed confirmation. In particular, body scaling, straightening and shape restoration were unavailable on the chosen Part. Material commands are intentionally unavailable for new features at Assembly level.

### Assembly in a nested Assembly

2 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `assemblyProjectCurveAction` | 705 | 271–310 | — | 242 | 0 / 0 |
| `assemblyWrapCurveAction` | 794 | 299–342 | — | 231 | 0 / 0 |

### Base in a nested Assembly

12 opened. Unavailable in this context were `featureShortcut4Action`, `featureShortcut5Action`, `extrusionAction`, `revolutionAction`, `sweep2dAction`, `sweep3DAction`, `helicalCurveAction`, `helicalSweepAction`, `loftAction`, `filletAction`, `chamferAction`, `shellAction`, `threadAction`, `holesAction`, `shaftThreadAction`, `drillPointAction`, `bodyScaleAction`.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `constructionPointAction` | 312 | 201–217 | — | 208 | 0 / 0 |
| `constructionAxisAction` | 317 | 207–220 | — | 208 | 0 / 0 |
| `constructionPlaneAction` | 269 | 199–200 | — | 216 | 0 / 0 |
| `sketchAction` | 401 | — | — | 288 | 0 / 0 |
| `curve3DAction` | 362 | 214–249 | — | 216 | 0 / 0 |
| `featurePrototypeAction` | 620 | — | — | 221 | 0 / 0 |
| `featureShortcut0Action` | 633 | — | — | 234 | 0 / 0 |
| `featureShortcut1Action` | 622 | — | — | 212 | 0 / 0 |
| `featureShortcut2Action` | 640 | — | — | 225 | 0 / 0 |
| `featureShortcut3Action` | 617 | — | — | 216 | 0 / 0 |
| `mirrorAction` | 555 | — | — | 207 | 0 / 0 |
| `patternAction` | 400 | — | — | 214 | 0 / 0 |

### Mechanical in a nested Part

11 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `mechKeywayAction` | 315 | 205–232 | — | 220 | 0 / 0 |
| `mechGrooveAction` | 309 | 196–250 | — | 222 | 0 / 0 |
| `mechSplineAction` | 293 | 200–220 | — | 229 | 0 / 0 |
| `mechFineSplineAction` | 304 | 199–209 | — | 228 | 0 / 0 |
| `mechInvoluteSplineAction` | 303 | 198–218 | — | 224 | 0 / 0 |
| `mechGearAction` | 392 | 327–333 | — | 254 | 0 / 0 |
| `mechInternalGearAction` | 539 | 490–508 | — | 277 | 0 / 0 |
| `mechBevelGearAction` | 386 | 322–328 | — | 240 | 0 / 0 |
| `mechWormAction` | 327 | 284–307 | — | 226 | 0 / 0 |
| `mechWormWheelAction` | 597 | 455–466 | — | 276 | 0 / 0 |
| `mechVPulleyAction` | 274 | 204–216 | — | 223 | 0 / 0 |

### Modeling in a nested Part

6 opened. Unavailable in this context were `straightenAction`, `restoreShapeAction`.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `modelTwistAction` | 424 | 98–106 | — | 258 | 0 / 0 |
| `projectionAction` | 298 | 76–83 | — | 228 | 0 / 0 |
| `projectionReliefAction` | 391 | 110–152 | — | 259 | 0 / 0 |
| `wrapSketchAction` | 313 | 83–87 | — | 236 | 0 / 0 |
| `wrapReliefAction` | 327 | 77–86 | — | 226 | 0 / 0 |
| `surfaceFeatureAction` | 293 | 80–83 | — | 226 | 0 / 0 |

### Owned in a nested Part

5 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `extrusionAction` | 318 | 50–1185 | 162 | 286 | 0 / 0 |
| `revolutionAction` | 323 | 50–1175 | 165 | 249 | 0 / 0 |
| `sweep2dAction` | 405 | 57–1154 | 325 | 202 | 0 / 0 |
| `helicalCurveAction` | 244 | 54–1182 | 182 | 220 | 0 / 0 |
| `helicalSweepAction` | 304 | 51–1150 | 169 | 220 | 0 / 0 |

### Sheet in a nested Part

13 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `sheetFromBodyAction` | 252 | — | — | 198 | 0 / 0 |
| `flatAction` | 249 | 199–203 | — | 220 | 0 / 0 |
| `bendAction` | 243 | 195–217 | — | 249 | 0 / 0 |
| `lineBendAction` | 287 | 203–284 | — | 221 | 0 / 0 |
| `sheetProfileAction` | 317 | 208–220 | — | 233 | 0 / 0 |
| `sheetRevolutionAction` | 280 | 80–84 | — | 242 | 0 / 0 |
| `twistedSheetAction` | 239 | 199–201 | — | 216 | 0 / 0 |
| `sheetFormAction` | 1086 | 257–287 | — | 230 | 0 / 0 |
| `sheetTransitionAction` | 283 | 215–237 | — | 195 | 0 / 0 |
| `rectangularSheetTransitionAction` | 248 | 213–241 | — | 204 | 0 / 0 |
| `sheetCutAction` | 439 | 77–85 | — | 227 | 0 / 0 |
| `unbendAction` | 203 | — | — | 200 | 0 / 0 |
| `bendBackAction` | 201 | — | — | 199 | 0 / 0 |

### Sheetowned in a nested Part

3 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `flatAction` | 282 | 47–1247 | 408 | 254 | 0 / 0 |
| `lineBendAction` | 246 | 50–1156 | 382 | 262 | 0 / 0 |
| `sheetProfileAction` | 316 | 50–1167 | 420 | 265 | 0 / 0 |

### Surface in a nested Part

7 opened. All requested actions opened.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `generalSurfaceAction` | 299 | — | — | 199 | 0 / 0 |
| `boundarySurfaceAction` | 199 | — | — | 200 | 0 / 0 |
| `surfaceSewingAction` | 200 | — | — | 185 | 0 / 0 |
| `surfaceIntersectionAction` | 196 | — | — | 199 | 0 / 0 |
| `surfaceTrimAction` | 198 | — | — | 199 | 0 / 0 |
| `surfaceFromSolidAction` | 61 | — | — | 193 | 0 / 0 |
| `surfaceThickenAction` | 211 | — | — | 202 | 0 / 0 |

### Base in a nested Part

28 opened. Unavailable in this context were `bodyScaleAction`.

| Action | Open | Input range | Finish Sketch | Cancel | Publications / uploads |
| --- | ---: | ---: | ---: | ---: | ---: |
| `constructionPointAction` | 391 | 226–303 | — | 284 | 0 / 0 |
| `constructionAxisAction` | 373 | 242–247 | — | 256 | 0 / 0 |
| `constructionPlaneAction` | 333 | 209–229 | — | 248 | 0 / 0 |
| `sketchAction` | 278 | — | — | 285 | 0 / 0 |
| `curve3DAction` | 299 | 239–260 | — | 251 | 0 / 0 |
| `featurePrototypeAction` | 408 | — | — | 256 | 0 / 0 |
| `featureShortcut0Action` | 374 | — | — | 283 | 0 / 0 |
| `featureShortcut1Action` | 392 | — | — | 262 | 0 / 0 |
| `featureShortcut2Action` | 401 | — | — | 258 | 0 / 0 |
| `featureShortcut3Action` | 358 | — | — | 250 | 0 / 0 |
| `featureShortcut4Action` | 384 | — | — | 270 | 0 / 0 |
| `featureShortcut5Action` | 409 | — | — | 262 | 0 / 0 |
| `extrusionAction` | 307 | 121–125 | — | 284 | 0 / 0 |
| `revolutionAction` | 414 | 110–140 | — | 250 | 0 / 0 |
| `sweep2dAction` | 507 | 384–444 | — | 221 | 0 / 0 |
| `sweep3DAction` | 308 | 233–250 | — | 259 | 0 / 0 |
| `helicalCurveAction` | 294 | 203–228 | — | 204 | 0 / 0 |
| `helicalSweepAction` | 315 | 228–241 | — | 214 | 0 / 0 |
| `loftAction` | 272 | 216–258 | — | 239 | 0 / 0 |
| `filletAction` | 96 | — | — | 243 | 0 / 0 |
| `chamferAction` | 97 | — | — | 249 | 0 / 0 |
| `shellAction` | 79 | — | — | 226 | 0 / 0 |
| `threadAction` | 487 | 248–260 | — | 280 | 0 / 0 |
| `holesAction` | 276 | 220–267 | — | 285 | 0 / 0 |
| `shaftThreadAction` | 266 | — | — | 229 | 0 / 0 |
| `drillPointAction` | 74 | — | — | 215 | 0 / 0 |
| `mirrorAction` | 569 | — | — | 249 | 0 / 0 |
| `patternAction` | 338 | — | — | 234 | 0 / 0 |
