# Automatic mechanisms and axial spring preview

## Delivered behavior

The December 8 local Windows build evaluates existing Assembly placement rows
into persistent joints, displays a green linkage with azure joint-center and
attached-Point grips, and solves several joints while dragging a grip. Manual
motion does not require a motor. A native Point supplies a persistent attachment
to the moving component. The yellow grounding symbol is 24 logical pixels and
retains its screen size during zoom. Ordinary Assembly editing and mechanism
interaction remain separate; double-clicking the mechanism root does not open
component Properties. Joint inspection retains the optional scalar lever through
the final mouse release.

Spherical and cylindrical joint kinds use the explicitly approved native
mechanism contract extension. Evaluation retains existing joint IDs; unchanged
evaluation does not create another Undo entry. Reference loss retains definitions
for repair. No required sidecar or geometry cache was introduced.

The spring correction resolves the existing exact `helical:rotation-axis:`
reference of the deforming Helical Sweep. This reference follows the first
Sketch normal, including feature and Body transforms. The previous direction
between the two wire endpoints was incorrect for fractional turns or an offset
end contour. The axial span is now the projection between attachments. The
moving grip retains its transverse offset and stays on the actual wire endpoint.
No native format change was needed for this correction. Non-helical axial
regions retain their existing attachment-defined direction.

For a unit axis **n**, fixed attachment **f**, projected length **L**, and axial
change **d**, the deforming-region equation is
`p' = p + n * dot(p - f, n) * d / L`. Coordinates in the base-Sketch plane remain
unchanged. This is the existing transient flexibility preview, not a physical
stress solution or an exact deformed B-Rep available for subsequent modeling.
The original document and calculated geometry remain unchanged by dragging.

The earlier spring preparation failure also required excluding authored route
annotations, seams and smooth-junction display edges from the material-only
deformation packet. Nominal reference geometry is retained for ordinary modeling.
Flexibility Tree icons now have visible dark-theme contrast. The axis hint and
limit explanations are localized in Czech, English, German, French and Russian.

## Verification

Artifacts below are under `build/verification/`.

| Check | Evidence and result |
| --- | --- |
| Independent spring equations | `spring-axis-native-1208.log`: fractional turns, radial endpoint offset, translation, 90-degree rotation, reversed attachments, repeated compression/extension, exact reset and endpoint grip passed. Every deformed vertex is checked against the world-space equation. The rotated fixture initializes both resolved and absolute placement rotation. |
| Existing flexibility behavior | The same executable passed leaf and axial regions, zero/one/two end cuts, fixed/deforming/moving composite regions, unrelated Bodies, independent occurrences, bounds, source loss, Undo and native reopen. |
| Saved user spring GUI | `spring-axis-saved-gui-final-1208`: 9.370 s, passed. Three actual 12-step Qt mouse gestures reached +9 mm, preserved every base-plane coordinate, retained the endpoint grip, and restored coordinates exactly with Escape. No body calculation or complete material-buffer upload occurred during dragging. |
| Saved spring interaction latency | Event plus synchronous framebuffer readback p50 62.1633 ms, maximum 69.6904 ms. This is not OS presentation latency or a general performance guarantee. |
| Endpoint Sketch entry | In that saved-spring run, Properties 408.835 ms, exact endpoint reference 310.679 ms, entry including the natural camera-settling interval 1235.22 ms; Cancel retained the document. This is a finite entry/Cancel regression, not an exhaustive Sketcher dimension/drag matrix. Sketcher code was not changed by the axis correction. |
| Five-language GUI | `spring-axis-all-languages-1208`: 32.628 s, passed. Creation, reference entry, inspection, resizing, OK/Cancel, limits, repeated gestures, native reopen and Undo/Redo; also repeated flexible Part inputs in mechanisms and explicit joint inspection. Axis-hint translations are checked in the actual dialogs. |
| Catalog validation | `spring-axis-translations-1208.log`: merged catalogs and supported-language coverage passed. |
| Existing spatial motion | `spring-axis-spatial-1208.log`: 648 updates, 216 articulated poses, 16 support orders, 18 camera-ray gestures, coupled stops, flexible followers, source guards and native roundtrip passed. |
| Automatic native joints | `automatic_motion_tests.inc` covers spherical point coincidence and independent ball equations, continuous rotation without an angular row, angular limits, cylindrical freedom, rejected unreachable targets, stable saved IDs and retained broken definitions. |
| GP10 GUI | `automatic-robot-gui-final-1208`: native Point creation, four inferred joints, center and Point drags moving multiple joints, exact Escape, native save/reopen, unchanged evaluation, mode separation and immutable material buffers passed. Ground-marker size was checked at zoom factors 0.5, 2 and 4 within one pixel. Preparation including definition commit/readback was 693.206 ms; event/readback p50 32.9955 ms, maximum 54.5646 ms. |
| Installed original GP10 | `robot-automatic-installed-native-1208.log`: four rotary joints, 30 reachable center targets, independent joint incidence, native identity and zero material calculations passed. Solver-only p50 0.0029 ms, maximum 0.0181 ms; these exclude rendering and interaction. |
| Start templates | `mechanism-start-mm-1208` and `mechanism-start-in-1208`: regenerated Assembly templates passed GUI creation in all five languages, including the first editable context and normal command availability. |

The earlier saved-spring test compared the display only with the same motion
implementation and therefore did not expose the wrong axis. The new independent
world-space assertions explicitly cover that failure. No passing result from the
earlier test is used as evidence for axial correctness.

## Authorized GP10 update and local binary

The original `config/lib/04-MANUFACTURERS/81-ROBOTS/02-YASKAWA/GP10/GP10.asmz`
now contains four inferred joints and one attached native manipulation Point.
The original mechanism ID is retained. Independent expanded-native comparison
confirmed identical components and placement rows; only mechanism data, the new
construction, history and dimension identifiers changed. All 17 Part files
present in that directory at transfer time remained byte-for-byte unchanged,
including the newly added Part 8 variants and `DQDQWD.prtz`.

`robot-automatic-transfer-20261208-170830/` contains the original Assembly backup,
hash manifest and installation record. Installed Assembly SHA-256:
`62f7b8862a9c168ccc14a074727328e97acb6d8ea7f4454c1d8c23a414f1ad49`.

The verified Windows GUI and CLI were installed at 17:08 on December 8. The
normal root `zima-cad.bat` remains unchanged. Dependency DLL hashes were checked
against the candidate runtime. The previous executable images and backups were
retained; the user's running STEP import was not terminated.

`spring-axis-motion-ready-1208/manifest.json` records delivery:

- GUI SHA-256: `B95B37B58D4764307272B3FC249F9224218901FEB2B1F3128916F66D8D3AB5A4`.
- CLI SHA-256: `F4BE0714E9879292863969E7B446E79DCA4378C08B0FC38DC12626CE8C3C8F26`.
- Previous runtime backup: `dev-runtime-spring-axis-backup-20261208-170829/`.

The user-requested GP10 window was launched from that installed GUI and observed
responsive as Instance 2. External computer-use initialization failed, so live
activation of Mechanisms was not claimed. The user can select **Mechanisms →
Evaluate constraints** and drag an azure center or diamond grip. The GIF
`automatic-robot-1208/robot-manual-motion.gif` contains actual successful GUI
frames from the multi-joint Point drag.

## Explicit limits and remaining scope

- The endpoint currently controls position. Requested tool/end-frame orientation
  control is not implemented and must respect available joint freedoms.
- Arbitrary closed-loop/cross-linked mechanisms are not supported by this tree
  solver. GP10 components 6 and 7 have no placement rows and remain outside the
  inferred moving chain; the test does not establish a complete six-axis robot.
- Opening the protected TOYOTA Assembly copy failed because it uses an older,
  unsupported native format. `mechanism-toyota-1208/opening.log` records that
  result; the original and its dependencies were not modified. Compatibility
  with that file has not passed and no conversion was performed.
- Linux execution was not verified. These are local Windows binaries, not a
  committed-source portable release, tag, signed package or publication.
- Large ZE0124 STEP import profiling remains separate. User-reported elapsed
  import times do not identify the bottleneck, and no competing import benchmark
  was started while the user was testing it.
