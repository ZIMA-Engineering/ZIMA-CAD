# Component multi-selection and two tread presets

## Behavior

Ordinary component clicks in the 3D View read Ctrl from the confirming mouse
event. Ctrl adds or removes occurrences; an ordinary click replaces selection.
Tree synchronization retains the complete selected wire group in both Assembly
and Mechanisms. A multi-selection does not expose a single-component origin grip.
The component context menu offers the shared appearance command and removal for
the selected group. Delete in the View or Tree uses the same removal operation.
Removal validates the complete group before publishing one history transaction;
references from surviving components or Sketches still block deletion.

Two factory texture choices replace the former stylized tread: individual
diagonal lens marks and alternating groups of five bars. Both retain the current
base color, roughness and metallic setting. Their default repeat is 60 × 60 mm;
these are illustrative color textures, not geometric embossing. See the
[asset record](../../config/textures/README.md) and
[complete imagegen prompts](../../config/textures/tread-prompts-20261210.json).
Existing native files keep their embedded images and mapping. No document format
or shared container-placement contract changes.

The reported plate has its large face in YZ (thickness along X). The existing
explicit projection selector must use YZ for that face; XY collapses one direction
and creates stripes. The read-only saved source had no texture, so its unsaved
in-memory mapping could not be established from the file.

## Windows verification

Tests used an exported release-1001 source tree with the scoped patches in
`C:/zcb/v9/r/s`, build `C:/zcb/v9/r/b`. GUI probes ran on private Windows desktops,
with isolated configuration and synthetic documents. They did not control or
replace the user's running application. This private build is verification
evidence, not a newly published release.

| Check | Result and local evidence |
| --- | --- |
| Native component removal | Passed existing cut/dependency cases and batch rejection, atomic commit, Undo/Redo and save/reopen; `build/verification/ctrl-actions-1210-native.log` |
| Actual View and Tree interaction | Passed event-only Ctrl, repeated toggle/replacement, complete wire selection in Assembly and Mechanisms, five-language appearance Cancel/unchanged OK/OK, three Delete routes with No/Yes and atomic Undo/Redo; `build/verification/ctrl-actions-1210-v5/results.json`, 15.772 s |
| Texture native/UI contract | Passed seven factory textures, both tread patterns on gray/red/blue, finish preservation, mapping and embedded pixels, native save/reopen and five-language labels; `build/verification/tread-palette-1210-final/results.json`, 33.054 s |
| YZ mapping oracle | YZ texture coordinates on the reported plate bounds match an independently permuted XY fixture; wrong XY differs, no material mesh rebuild; images in `build/verification/tread-palette-1210-final/images` |
| Complete application texture scene | Passed repeated/nested occurrence frames, Cancel/OK/unchanged OK/Undo/Redo, both presets, light/dark/light and resizing; zero material mesh publications and GPU mesh uploads during the guarded appearance operations; `build/verification/tread-scene-1210-v2/results.json`, 9.107 s |
| Localization | Five merged INI/JSON catalogs, 6,048 keys, 5,589 source calls, no missing keys, no empty values or changed placeholders; `build/verification/ctrl-tread-localization-1210.json` |

The application executable used for the focused selection and texture-scene
checks had SHA-256
`6d70d0d0ac7c8eb079344d67634bee187ad7bf13ef1b9d2beee6ee741c69210e`.
The native appearance test had SHA-256
`baab87fcb18e4a4cbd216a2fdad46cc80e8fb25298d2bd1a55e7142c20e9c060`.

The selected-wire image comparison checks the azure wire mask, not unrelated
lit sphere pixels: repeated identical Windows GPU draws differed by one channel
unit at four non-wire pixels. No tolerances were added to material geometry or
reference-identity comparisons. Recorded times are whole test durations, not
promises about large-Assembly interaction speed. Native Linux execution and the
user's physical Ctrl key interaction remain unverified. Context Color uses the
same QAction as the tested appearance command; the test verifies menu presence
and separately exercises the command, rather than clicking that menu action.
