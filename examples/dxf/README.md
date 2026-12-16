# Workshop drive

[Workshop-drive.dxf](Workshop-drive.dxf) is an original ZIMA-CAD demonstration
drawing. It can be bundled with the application and shown in demonstrations.
The drawing uses millimetres, A3 landscape and a 1:1 scale. It is an illustration
with sampled tooth outlines and simplified section details. Do not manufacture
parts from this illustration.

Open the file and fit the drawing. The large gear and pinion have 64 and 36
teeth. The eight DXF dimensions include a 100 mm centre distance. Try selecting
a dimension, measuring between the centres, hiding the centreline layer and
zooming into the shaft section.

For a new gear, switch to **Mechanics**, choose **Spur gear**, enter the
dimensions and choose the elements to draw. Confirm the preview and pick the
centre once. Escape before picking cancels placement. **Profile section**
inserts a cross-section at its source sketch origin in the same way. Each
insertion creates an ordinary DXF block reference and needs no linked Part.

## Performance check

Run the DXF editor verification with `ZIMA_VERIFY_DXF_ONLY=1` and
`ZIMA_VERIFY_DXF_FILE` set to an absolute path to a DXF test drawing. Use the
normal GUI test environment. The check edits a temporary copy. It measures
opening, fitting and painting, 24 frames per gesture, line confirmation, and
saving with a second read. It compares the original entities and verifies
that Undo restores the image. Pointer timings for tools measure interactive
feedback before confirmation.

The external reference drawings used for performance checks are excluded
from this example.
