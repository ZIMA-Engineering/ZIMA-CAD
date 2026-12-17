# Render

Render creates an image of calculated geometry. A Part Render Body or an
Assembly Render scene owns its settings, cameras, lights and retained images.
It does not create or change material.
Available in [Windows 2026112301](releases/2026112301.md). See the
[design and acceptance scope](RENDER_BODY_DESIGN.md) and
[finite verification](verification/20261123-render-and-hole-properties.md).
The interaction refinements below are in the current development follow-up;
their [acceptance record](verification/20261123-offset-render-straighten.md)
tracks verification separately from release publication.

## Assembly scenes (development follow-up)

Activate the owning Assembly and choose **Create Render**, also available from
the **Renders** group below Sections. Choose **Visible components** or
**Selected components**. The latter uses the shared reference-entry fields:
click a field to select or replace a component in the Tree or View, use the
independent eye to inspect it, and clear to remove it from this scene.
Selections identify immediate occurrences, including inserted subassemblies.
Repeated occurrences retain their own placement and appearance. Explicit selection
can include a hidden available component; suppressed or missing sources require
repair. It does not change ordinary component visibility.

The initial camera follows the current View in the owning Assembly frame.
Cameras and lights use the existing placement controls and exact native references.
Explicit Regenerate updates their attachments. A missing reference retains its
last valid frame for repair. Activating a nested Assembly keeps the outer scene as
passive context; the Render belongs to the active source Assembly.

**Save to Assembly** retains the selected image in the scene. The normal document
Save writes it inside `.asmz`; no image sidecar is required. Native Assembly schema
54 adds Render storage. Existing schema-53 files can be converted explicitly on
copies with `zima_convert_assembly_53`; ordinary loading has no legacy fallback.
Both start templates are part of the change. See the
[Assembly acceptance record](verification/20261207-assembly-render.md) for current
verification and installation status. This is not a published-release claim.

## Create a scene

1. Calculate the source Bodies and choose the desired initial View.
2. Activate the Part root and choose **Create Render**.
3. Keep **Visible Bodies**, or choose **Selected Bodies** and select the source
   Bodies in the Tree or View. Set the image dimensions and sampling quality.
4. Confirm with OK. The new Render Body becomes active and exposes Render tools.

Visible mode includes available material results preceding the Render Body in
history. It omits hidden/suppressed Bodies, consumed Boolean inputs and FEM or
Render Bodies. Explicit selection retains the selected identities independently
of ordinary visibility; it can include a consumed input or a Boolean result.
All selected Bodies share shadows, reflections and lighting in one image.

The initial camera follows the current orthographic or perspective View. The
initial background copies the View gradient. Source colors, opacity, roughness
and metallic finish come from Modeling. Render settings can override roughness
and metallic finish for the whole scene while retaining source colors.

## Cameras and lights

Use **Camera**, **Light**, **Sun** or **Spotlight** to add a placed scene object. These
commands use the ordinary internal Properties window and shared placement
controls: reference entry/replacement, independent inspection, position,
orientation, corrections and whole-Origin placement. The default Origin comes
from the first selected source's material Body; other source Origins can be
selected explicitly. New objects immediately arm the first placement reference.
Missing references retain the last valid frame for repair.

A perspective camera uses its field of view. An orthographic camera uses its
frame height. Choose the active camera in Render Body properties. Deleting that
camera leaves the scene awaiting an explicit replacement.

**Light** emits in every direction from its position. It has luminous power in
lumens and radius in millimetres. **Sun** emits parallel rays with illuminance
in lux and angular radius in degrees. **Spotlight** adds a directed cone, its
full angle and edge softness from zero (sharp) to one (fully softened). Luminous
power describes the total cone output; narrowing the cone concentrates that
power. Finite lights use inverse-square distance attenuation. Radius controls
soft shadows. Disabling a light removes its illumination; hiding its View marker
only hides the editor marker. Local +X is the camera/Sun/spotlight direction and
local +Z is camera up.

Single-click selects an object. Double-click exposes its position annotations;
Properties are available from the context menu. Creation and editing use the
same window. Cancel discards pending edits; unchanged OK adds no Undo step.

Camera and light markers, including their adjacent labels, use dimension yellow
in ordinary display. Hover and selection change the wire color at the same
screen size in Parts and Assemblies. The marker is drawn once at its model
anchor, even during zoom or dimension inspection.
Enable **View from camera** in Camera Properties to follow pending position,
orientation and camera parameter changes live. The cyan composition frame has
the configured output aspect ratio; its rays match the final render, including
portrait and wide images. Unchecking the option or closing Properties restores
the preceding modeling view. The Tree/View context action remains a one-time
view change. Properties drafts are visible in cyan, including hidden markers.

The spotlight, live-camera framing and corrected yellow wire rendering are a
verified development follow-up; see the [acceptance record](verification/20261123-render-spotlight-live-camera.md)
for publication status and platform limits.

## Calculate and export

Choose **Render image**. The command captures the calculated Bodies, appearance,
camera, lights and quality settings. A private background worker renders that
snapshot while you can switch back to the model and continue working. Editing
the source does not restart or cancel the job. A completed earlier state is
labelled as a historical snapshot, and can still be retained or exported.

The separate **Render** tab displays the result and progress. **Render gallery**
in the right command toolbar reopens it when a job or retained images exist.
Closing the tab leaves the computation running; **Stop rendering** cancels it.
Closing the owning document stops its job. The current implementation runs one
job at a time, with at most four workers and at most half the available logical
CPUs (at least one). It publishes previews at most four times per second. It
never evaluates CAD geometry or refreshes the model scene for progress updates.
These bounds reserve capacity; interaction performance still requires measurement
on representative hardware and models.

More samples reduce noise; additional bounces permit more indirect illumination
and reflections. Exposure changes lit objects while preserving the background.
Use the mouse wheel to zoom around the pointer, with the same direction and
steps as Drawing. Hold the middle and right mouse buttons together to pan.
Commands are in the usual right-hand column; image selection is on the left.

Export the selected completed image with **File > Export (F7)** or **Export** in
the gallery. Choose JPEG (`.jpg`/`.jpeg`) or PNG (`.png`). The output has the
configured dimensions, without View axes, markers or selection feedback. Export
cancellation leaves the document unchanged. The shared atomic image writer
preserves an existing output if encoding or replacement fails.
Image Export is available in the Render image tab, not among the scene's
modeling commands.

## Retained gallery inside a Part

**Save to Part** explicitly adds the completed snapshot to the Render Body's
embedded gallery. It does not automatically save every render. Several images
can be retained or exported separately. Right-click a saved image in the left
gallery to rename or delete it; Rename opens its inline name editor. Retaining,
renaming and deleting are ordinary Undo/Redo transactions. The normal Part Save
stores them inside `.prtz`, including small thumbnails; no external image file
is required to reopen the gallery. Retained images are historical records and
do not change when the model changes.

Full-resolution images use lossless PNG compression. Undo and document copies
share immutable compressed buffers. Opening the gallery loads small thumbnails;
a full image is decoded only for display/export. Geometry and solving never
consume these images. File size and save/open work increase with the number and
resolution of retained images. Deleting images reduces the next saved document;
Undo may keep their shared buffers alive until its history is released.

## Initial limits

The shared native CPU ray renderer uses calculated solid geometry and embedded
surface textures, including their mapping and occurrence transforms. Animation,
depth of field, glass refraction and denoising remain separate work. Surface opacity provides transmission
without glass refraction. Low sample counts can show visible noise. Missing or
invalid sources/placements must be repaired before rendering; the renderer does
not regenerate CAD geometry to repair them. Native Linux execution has not yet
been verified for this feature.
