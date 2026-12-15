# Native ZIMA-CAD library

This directory is reserved for reviewed native reusable content such as
fasteners, gears and keyway definitions. Add only current ZIMA-CAD library
assets and their required previews or metadata.

## Mannequins

Each of the four figures in `01-FIGURES` has a self-contained `.prtz` Part
for assembly insertion and a `.glb` source for the figure tab. Save a Part
under a new name in your project before changing its pose. Double-click
the figure in the Part View to [move its joints](../../../doc/IMPORT_COMMANDS.md#blender-models-in-a-part).

These original stylized examples have 17 joints each. The nominal height
in millimetres is part of each filename. Do not use the examples as
validated anthropometric data.

To rebuild the assets, run Blender 5 in background mode with an empty
destination outside the library. Blender is only needed to author the assets.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/build-figure-library.py -- OUTPUT
```

To rebuild a native example, import its GLB into a new Part with the same
base name. Confirm the original pose and save the Part. The embedded rig
remains editable without the source file.

The `zima_cpp_figure_ui_contract` test opens all four GLB assets and checks
joint manipulation, skin deformation, Undo/Redo, copy protection, pose
round-trip and each vertex of the frozen STL.
