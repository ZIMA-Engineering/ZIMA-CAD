# Native ZIMA-CAD library

This directory is reserved for reviewed native reusable content such as
fasteners, gears and keyway definitions. Add only current ZIMA-CAD library
assets and their required previews or metadata.

## Mannequins

The four reference figures in `01-FIGURES` are self-contained GLB files
for the [figure tab](../../../doc/IMPORT_COMMANDS.md#blender-figures-and-static-meshes).
They are original stylized examples with 17 joints each. The nominal height
in millimetres is part of each filename. Do not use the examples as
validated anthropometric data.

To rebuild the assets, run Blender 5 in background mode with an empty
destination outside the library. Blender is only needed to author the assets.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/build-figure-library.py -- OUTPUT
```

The `zima_cpp_figure_ui_contract` test opens all four assets and checks
joint manipulation, skin deformation, Undo/Redo, copy protection, pose
round-trip and each vertex of the frozen STL.
