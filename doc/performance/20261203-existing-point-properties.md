# Existing Assembly Point Properties

## Scope under verification

An unchanged standalone Point in the active root Assembly can retain its current
base presentation while Properties initializes its controls, references and
inspection. Any changed definition follows the existing full preview path.
Source generation or viewer publication changes also invalidate retention.
Cancel or unchanged OK retains the input only after normal source refresh.

The reference-publication eligibility is expanded only to histories consisting
of standalone Points and Point Features, with no independently displayed Sketches,
inspection or extra local-Origin context. A Point Feature's native owned Sketch
does not display as a Sketch and does not add an app-only reference overlay.
In those histories the scene's original-reference
packet is exactly the authored packet produced by `build_scene`. Material cuts,
other reference history types, nested editing and Sketch contexts keep their
existing preparation. Shared placement solving and native formats are unchanged.

The GUI regression adds four unchanged open/close cycles, checks zero base
publications and unchanged document/camera, and exercises an exact coordinate
change, private preview, Cancel/OK, Undo/Redo and native persistence. Verification
and representative timing are pending. No new UI text is introduced by this
performance change. Linux and packaged-runtime verification are not performed.

## First verification and measured limitation

The focused Windows GUI `ASSEMBLY_REFERENCE_TOOLS` and `REFRESH_SCOPE` gates passed
with the first candidate. The former exercised four unchanged open/close cycles,
changed coordinates, Cancel/OK, Undo/Redo and native persistence. The latter also
checked source geometry and appearance refresh. Translation coverage passed in
all five languages (32.77 s); this performance change adds no text.

The representative mixed-history fixture exposed an eligibility gap: an existing
Point still opened in 14.58–14.83 s and closed in 6.72–6.91 s, with one base
publication at each transition. The Point Feature's undisplayed owned Sketch
prevented retention. These are failed performance observations, not a speedup.
The eligibility check and focused GUI fixture now include that exact native
ownership case.

## Updated mixed-history result

The updated `ASSEMBLY_REFERENCE_TOOLS`, `REFRESH_SCOPE` and `ASSEMBLY_REFRESH`
GUI gates passed. The focused Point fixture includes an authored Point Feature
and verifies its unchanged definition through all four retained cycles. Native
frame conversion is covered by `assembly_surface_frame_tests.inc`: reused and
fresh complete reference packets serialize identically for repeated, rotated
nested occurrences and three coordinate changes.

The serial `point-owned-sketch-properties` measurement used the same private
ZE0064 Assembly, including its 1,228,282 triangles, and the same authored Point,
Point Feature and Pattern setup as the full baseline. Only the timed object was
filtered to Point; setup, snapshot, camera, triangle and calculation checks were
retained. Four open/close cycles passed:

| Action | Previous mixed-history samples (ms) | Updated samples (ms) |
| --- | --- | --- |
| Open Point | 14829.5, 14585.1, 14578.4, 14650.1 | 857.630, 865.299, 873.414, 919.593 |
| Cancel / unchanged OK | 6743.60, 6764.54, 6907.49, 6723.71 | 207.052, 208.298, 215.392, 207.231 |

The median improvement is approximately 16.8 times for opening and 32.5 times
for closing. Every updated operation made zero base-scene publications, GPU
uploads and body calculations. This meets the one-second target for this Point
fixture; it does not establish that target for Point Feature, Pattern or every
Assembly history. Those command paths still need work.

The complete filtered run took 170.92 s, dominated by first load and fixture
authoring. Peak sampled working set was 18,273,148,928 bytes. The local development
runtime was updated to SHA-256
`20bc66f84e551c08a145e87fb77ee1739854dfcd0dcc6263381af1d3d0c732bd`
through the unchanged root `zima-cad.bat`. No running user instance was replaced.
This is a local candidate, not a packaged GitHub release. Broad Console
verification remains incomplete; its separate failures are being investigated.
