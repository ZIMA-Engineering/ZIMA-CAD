# Render

## Before you start

Calculate the source solid Bodies in a Part, or open an Assembly with calculated
components. Set their colors and appearance, then arrange an initial View.

## Steps

1. Activate the Part root or the owning Assembly and choose **Create Render**.
2. Keep **Visible Bodies**, or use **Selected Bodies** to choose explicit
   sources. In an Assembly these options are **Visible components** and
   **Selected components**. Set image dimensions and sampling quality, then confirm **OK**.
3. Add or edit cameras and lights as needed. Select the active camera in
   Render properties.
4. Choose **Render image**. The separate Render tab displays progress and the
   result; **Render gallery** reopens that tab.
5. Export the completed image as PNG or JPEG. Use **Save to Part** when you also
   want to retain the snapshot inside the native Part, or **Save to Assembly**
   for an Assembly. Save the document to store the gallery in `.prtz` or `.asmz`.

Explicit source fields support Tree/View selection, replacement, independent eye
inspection and removal. Repeated and nested components keep their own positions,
colors and textures. Rendering does not change their construction positions.

![Assembly Render properties](images/dialogs/en/assembly-render.png)

Camera and light symbols keep their screen size as you zoom in Parts and Assemblies. Hover over a symbol or select it to highlight its outline in cyan.

## What to check

Rendering uses a snapshot of already calculated geometry. Source edits do not
rewrite an older rendered image. Closing the Render tab leaves its job running;
**Stop rendering** cancels it, and closing the owning document stops the job.

More samples can reduce visible noise. Retained images remain historical records
and increase document size. Animation and glass refraction remain outside this
scope. Assembly scenes are a development follow-up; see the linked verification
record for availability.

See [Render](../RENDER.md).
