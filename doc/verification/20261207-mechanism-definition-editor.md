# Planar mechanism definition editor

## Scope

The Mechanisms application now exposes **Define planar mechanism**. The shared
internal Properties window creates and edits native `PlanarMechanismDefinition`
metadata. Assembly construction placement and the protected placement solver are
unchanged. No format change, migration or required sidecar is introduced.

Components are selected in Tree or View through the shared reference controls.
Only immediate components of the active owner can become members. Exact authored
points/axes, including geometry inside a member, define revolute/sliding joints.
XY/XZ/YZ or an exact selected plane defines the motion frame. Existing arbitrary
stored frames are retained. The independent eye inspects geometry; clearing a
support retains its joint and reactivates entry. Clearing a member removes that
membership row, unless a mechanism definition still depends on it.

Placement rows retain stable native identity. Their policies preserve the
construction equation, adopt it as a supported joint, or explicitly release it
for this mechanism. Source grounding has a separate explicit release. Neither
operation changes ordinary Assembly placement. Limits use canonical radians/mm,
with the shared unit fields handling display conversion. Preparation remains the
separate manual-control command. Unchanged OK does not commit or calculate.

Definition Tree entries support Properties, double-click editing and deletion.
Single click does not edit. All writes remain in the active immediate owner,
including nested Assemblies; creation/editing share the same dialog.

## Verification

Candidate build completed in `mechanism-definition-build-1207-d.log` under
`build/verification`. Earlier logs `-a` and `-b` record test-code compilation
corrections: `findChild` must query the Qt base class of `UnitDoubleSpinBox`, and
construction preservation is compared through native serialization because
`PartOccurrence` intentionally has no general equality operator. No production
contract was weakened to pass those checks.

`manual-mechanism-workspace-1207-definition-b/results.json` records:

| Check | Result |
| --- | --- |
| Assembly workspace and actual GUI interaction | Passed, 100.651 s |
| Five-language catalogs and coverage | Passed, 24.307 s |

Each of `cs`, `en`, `de`, `fr`, `ru` exercises:

- Creating a two-member mechanism with actual Tree and View selection, incomplete
  confirmation rejection, member clear/re-entry and independent inspection.
- Adopting, releasing and restoring a placement row, and preventing removal of
  its target member. Authored point supports, clear/re-entry on the same Tree
  item, inspection and structural joint removal preserve the other joint ID.
- Required selected-plane input, exact owner/plane storage and independent eye;
  top-anchored resizing and the ordinary internal window presentation.
- Native commit, unchanged OK, Cancel, actual Undo/Redo, save/reopen, preparation
  for manual View control, Tree deletion and deletion Undo. Construction remains
  byte-equivalent in native serialized data except the intended mechanism field.
- Independent pivot/radius equations for the GUI-authored revolute joint;
  rejection beyond its limits retains the previous accepted pose.
- A new prismatic mechanism with axis inputs, rejection of point inputs, explicit
  grounding release, reversed-limit rejection and middle-button double-click OK
  from View. The independent axis-coordinate check verifies 17 to 23 mm travel.
- Existing root and nested definitions, protected solution-branch joints,
  unchanged confirmation and a real nested-name edit with Undo. Parent ownership
  and construction remain unchanged. No authoring step calculates an OCCT Body.

The same run retains all 15 existing manual root/nested/limited-slider cases,
five unsupported-drive rejections, actual drag/Reset/Escape/middle-OK/Cancel,
source replacement, Light/Dark/Light and geometry-upload checks.

Native regression logs `mechanism-definition-native-core-1207.log` and
`mechanism-definition-native-motion-1207.log` pass the existing 17,292-pose
circle-intersection oracle, slider/slotted-lever/limit/rank tests, and 2,304 native
forward/reverse poses across point/axis supports, branch, scale and 3D frames.
The measured native move/transform average in this run is 0.03193 ms; it excludes
rendering and GUI and is not a large-Assembly responsiveness claim or a speedup.

Five actual native dialog captures were visually inspected. Ten command captures
and five dialogs are copied unchanged with hashes in
`doc/guides/images/capture-manifest.json`. Both commands have all-five-language
guides. `www/build.py` and `www/check.py` pass: 154 command guides, 942 HTML pages,
27,247 local references, exact native images and runtime/public inventories.

## Remaining boundaries

The editor and evaluator currently support planar revolute and prismatic joints.
Screw/gear/belt/chain couplings, spatial robot motion, connected-curve cam contact
and drive/player remain separate work. Assembly placement limits cannot yet be
adopted or released without their explicit coordinate/phase adapter. Branch
authoring is not exposed; a joint referenced by a stored branch cannot be deleted
here. Missing bindings remain visible for repair/removal and are never silently
rebound to another row.

The new GUI matrix does not separately exercise stale-session submission,
lost-source repair, arbitrary stored-plane restoration, cylinder/sphere picking,
inch/radian presentation or non-Origin View support picks. Those remain explicit
UI coverage gaps; shared/native tests do not substitute for those mouse cases.
Linux and representative large-Assembly end-to-end measurements are unverified.
The reported `EQWEQE.prtz` deformation remains deferred at the user's request.

## Local delivery

Candidate GUI SHA-256:
`04979bcd2dd4cdc24aefa525e677b47fa91b3e996a3feadf33bc7dab69d91e38`.
The delivery script preserved the previous executable and checked the installed
runtime through the complete Assembly-mode/authoring GUI matrix (101.303 s,
exit code zero). All 224 candidate runtime DLLs matched installed files. The final
receipt is `build/verification/postrelease-mechanism-definition-delivery-20261207/receipt.json`.
It reports `installed-and-verified`.
The launcher, CLI, user configuration, templates and original models are unchanged.
No GitHub publication is part of this local verification record.
