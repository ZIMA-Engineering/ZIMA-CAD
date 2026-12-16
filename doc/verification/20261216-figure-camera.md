# Figure camera, occurrence preview and assembly save verification

Windows x64, MSVC Release, 2026-12-16. The GUI checks used an isolated
desktop and the development runtime. No file format or UI string changed.

## Figure authoring and editing

The Blender generator now applies its joint limits to every supplied rig.
Rebuilt the four Blender sources, exported their GLBs and compared the
binary mesh payload and joint order with the previous assets. Reimported
the changed rigs into copies of the native Parts, preserving document
identity and pose. Man-1800 was already constrained and unchanged.

- Checked the local head limits on the four reopened models by requesting
  rotations of 85 degrees in each direction and checking the authored
  70 degree limits within 0.01 degree.
- Ran the Part pose dialog on copies of Boy-1360, Girl-1260, Man-1800 and
  Woman-1680. Tested the mounted camera, hand control, head yaw and pitch,
  wheel suppression and drag cancellation. The camera uses the rig's mount
  and field of view. Joint limits come from the imported Blender data.
- Checked source replacement with a distinct material colour and Cancel.
  Saved both changed and unchanged test Assemblies with component origins
  shown and hidden. Compared the displayed frame during save and the final
  framebuffer to the initial image. Checked the thumbnail and revision.
  These checks cover the fixture. The original large Assembly was not
  available for an identical interactive run.

## History recovery

The regeneration failure already opened the reference repair guide.
The verification driver now chooses the failed feature through that guide,
checks the draft and returns to the guide on Cancel. Edge pruning uses the
kernel edge map of the rollback input, including when display packets are
filtered.

## Test scope

Eight selected GUI contracts passed in the final Windows run, covering
figure editing, dependent Fillet repair, Save Copy, component properties,
edge treatment editing and creation, Family Table and component positions.
Ten targeted native and UI checks also passed, including translations,
history recovery, Family Table and edge treatment. This was a targeted
run. Linux and the complete startup suite remain unverified.
