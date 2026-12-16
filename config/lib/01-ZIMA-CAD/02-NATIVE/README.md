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

## Workshop equipment

`02-WORKSHOP` contains four independent visual Parts for arranging a machine
layout. Insert the `.prtz` files in an Assembly. Each embeds its own coloured
mesh. The models have no articulated joints, mating faces or mass contribution.
Their local XY plane coincides with the floor or supporting surface.

* The stool has a 650 mm seat height.
* The pallet truck has lowered 1150 mm forks with an outside span of 520 mm.
  Its forks point along positive X. Insert the pallet and truck at the same
  origin to put the forks between the runners.
* The Euro pallet measures 1200 × 800 × 144 mm with its long side along X.
* The R-KLT 4315 bin measures 396 × 297 × 147.5 mm. Place its origin
  144 mm above the pallet origin to rest it on the deck.

These are original illustrations for visual layout. Check working clearances,
load ratings and dimensions against the actual equipment. Reference dimensions
come from the [EPAL pallet drawing](https://www.epal-pallets.org/fileadmin/user_upload/ntg_package/Presse/EN/Supporting_material/PPWR-Conformity-declaration_EPAL-1_EN.pdf#page=6),
the [Jungheinrich AM 22 range](https://www.jungheinrich.cz/produkty/manipulacni-technika/rucni-paletove-voziky/am-22-492244)
and the [SSI Schäfer R-KLT range](https://www.ssi-schaefer.com/resource/blob/1738870/24c06b5a321a7005dacebc37039762e2/a34-general-catalogue-chapter-a-bins-pdf-dam-download-en-15826--data.pdf).

Rebuild the GLBs and preview images in an empty staging directory with
Blender 5. The native Parts are separate assets and must be updated and
verified whenever the mesh changes.

```sh
blender --background --factory-startup --disable-autoexec --python-exit-code 1 --python tools/build-workshop-library.py -- OUTPUT --preview
```
