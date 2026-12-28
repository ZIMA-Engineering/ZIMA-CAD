# CAD migration and coordination trials, 2026-12-28

The Windows development build uses optional converters in separate processes.
The native document stores the imported geometry, placement and topology.
After saving, keep the generated native component files with an Assembly.
The original file and temporary transfer files are unnecessary for reopening.
No Part, Assembly or Drawing format changed.

## Choosing an input

| Source | Available route on this branch | Boundaries and next check |
| --- | --- | --- |
| SolidWorks | `.SLDPRT` and `.SLDASM` through OpenSWX, STEP AP214 and the shared import transactions | Validate saved bodies, completeness, revision, assembly transforms and units. Drawings, mates, source equations and configurations are outside this route. |
| Autodesk Fusion | A self-contained `.f3d` through MitCad CLI | One matching replay report required. Linked designs and `.f3z` need separate dependency handling. |
| Inventor | A self-contained `.ipt` through MitCad CLI | One matching replay report required. No IAM import. |
| FreeCAD | Existing [FCStd reader](../IMPORT_COMMANDS.md) and saved BREP fallback | Retain direct recovery of supported sketches and features. |
| Pro/ENGINEER and Creo | Existing [Neutral reader](20261214-proe-neutral-reader.md), `.neu` and `.neu.N` | Ask for Neutral with dependencies or STEP. Native Creo PRT and ASM remain prospective. |
| SolidCraft, MitCad | Existing installed CLI routes for `.sc` and `.mitcad` | Geometry via STEP. Keep scripts and external design references outside the adapter. |
| NX, Solid Edge | Request a STEP product structure | Evaluate Parasolid transfer separately. A PRT suffix alone cannot distinguish NX, Creo and other products. |
| CATIA V5 | Request STEP with product structure and placements | Test CATPart definitions, CATProduct occurrence paths and mirrored placements separately. |
| VariCAD | Request [STEP with analytical surfaces](https://www.varicad.com/userdata/files/manual_EN2020.pdf#page=17) | No direct DWB reader. |
| Archicad, Revit, Tekla | IFC geometry in a single grouped component per file | See the [coordination tool](../../tools/ifc/README.md). Live BIM revision handling remains open. |

Further candidates include Rhino 3DM, JT, ACIS SAT/SAB, Onshape STEP
and OpenSCAD CSG. Prefer an analytic transfer with a measurable reference
solid. A display mesh can serve as context with its accuracy declared.
The [cadmpeg format matrix](https://github.com/cadmpeg/cadmpeg) is a useful
survey and fixture source. Recognition of a container or selected records
is insufficient evidence that a complete production solid can be rebuilt.
An alternative [sldprt2xt](https://github.com/cehaho/sldprt2xt) extraction
would still require a Parasolid reader.

## Converter setup

Windows builds include swx2step beside the GUI and CLI. Import does not
require installation, a preference or a PATH entry. An explicit absolute
ZIMA_OPENSWX path overrides the bundled copy. The remaining readers and the
Linux SolidWorks reader require independent installation. Use a full path
in the environment or the layout below. Do not copy
foreign Qt or OCCT DLLs into the ZIMA-CAD executable directory.

| Variable | Windows development layout | Tested build |
| --- | --- | --- |
| `ZIMA_OPENSWX` | `swx2step.exe` | [OpenSWX ed61bfbb](https://github.com/schwitters/openswx/tree/ed61bfbbbc2a3451d0a305e2ea9d914aa0d3f66a/libopenswstep) |
| `ZIMA_MITCAD_CLI` | `mitcad/bin/mitcad-cli.exe` | [MitCad v0.97.0](https://github.com/mitcad/Mitcad/releases/tag/v0.97.0) |
| `ZIMA_IFCCONVERT` | `ifc/IfcConvert.exe` | [IfcConvert 0.9.0post1](https://github.com/IfcOpenShell/IfcOpenShell/releases/tag/ifcconvert-0.9.0post1) |

On Linux the same adapter uses executable names without `.exe`. Install
the complete MitCad and IfcConvert runtimes in their own directories.
The tested IfcConvert package carried OCCT 7.8.1. The application uses
OCCT 8.0.1. The subprocess boundary avoids an in-process ABI dependency.
Direct C++ linkage to the downloaded package has not been validated.

The [libopenswstep README](https://github.com/schwitters/openswx/blob/main/libopenswstep/README.md)
identifies its MIT license. Keep upstream and dependency notices. Build
from a full checkout including the sibling libraries. With C++20, CMake,
zlib and a pugixml 1.15 installation discoverable through CMake, run

```sh
cmake -S openswx/libopenswstep -B out/swx -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build out/swx --config Release --target swx2step
```

On Windows set `CMAKE_PREFIX_PATH` to the pugixml prefix and set
`ZLIB_INCLUDE_DIR` and `ZLIB_LIBRARY` to the SDK include directory and
import library as needed. Place the helper and its required runtime files
in a trusted directory. No converter binaries are checked into Git or
automatically included in portable distributions. Review each package and
its redistribution requirements before shipping.

## How geometry is accepted

- OpenSWX reads a staged standalone Part or an Assembly in its original
  directory so sibling references remain available. Reject incomplete exit
  status, missing components, outdated-body notes, unexpected summaries,
  malformed transfer headers and skipped STEP parts. The helper protocol is
  version-sensitive. A clean report cannot establish completeness by itself.
- [MitCad replay](https://github.com/mitcad/Mitcad/tree/88257ad2eb4f26f0d1deb677a14b2011c4541d45/core/import-replay)
  uses stored geometry during replay. The [Fusion and Inventor adapters](https://github.com/mitcad/Mitcad/tree/88257ad2eb4f26f0d1deb677a14b2011c4541d45/core/ffi-imports/src)
  can use saved ShapeManager bodies at different stages. A matching final
  result does not imply editable history at every intermediate operation.
  ZIMA accepts a report with bodies, no extra bodies, no external or linked
  components and a matching final result, then exports that temporary design
  to AP214 in millimetres. See also the [SolidWorks replay code](https://github.com/mitcad/Mitcad/blob/88257ad2eb4f26f0d1deb677a14b2011c4541d45/core/import/src/sldprt_replay.rs).
  ZIMA does not retry rejected OpenSWX inputs through a second reader.
- The optional native reconstruction accepts a single validated solid at an
  identity product transform, with no face-specific appearance groups.
  Analytic plane pairs and cylinder axes define a rectangular extrusion,
  a drilled plate, a cylinder or a concentric tube. The resulting dimensions
  and direction are inferred. Multiple source operations may collapse to one
  extrusion. No imported equation is executed.
- Use the existing recovery validator. Require a valid native result, a
  volume difference at most `1e-7 + 1e-8 * savedVolume` in mm³, centroid
  distance at most `1e-6` mm and no residual solid after either Boolean
  subtraction. If recovery fails, retain the independently validated
  transferred BREP. This check compares the native candidate with the
  transfer. Agreement with the vendor model is a separate test.

## Windows trial evidence

The [cadmpeg corpus](https://github.com/cadmpeg/cadmpeg/blob/747b262061f49d1f980651556528ee53d821dc35/corpus/README.md)
provided 21 SolidWorks examples with STEP partners plus two NIST FTC inputs.
Among those 23 files, 22 completed import, Undo, Redo and save. Ten recovered
a native extrusion and twelve retained imported geometry. The ellipse example
was rejected. All 22 reopened, regenerated and exported. Twenty paired reference
solids gave zero residual solids in both directions. The largest difference of
analytical bounds was below `5e-13` mm. The independent, differently revised
FTC-06 reference differed by about 11.15 mm³ and a Boolean check failed.
FTC-08 lacked a paired reference in this run. Neither counts as verified
equivalence.

Two complete [assembly fixtures](https://github.com/dsandall/sld2step/blob/main/samples/manifest.tsv)
from [Semi-ATE](https://github.com/Semi-ATE/3D-Models) reopened with
97 and 5 placed components respectively and two shared Part definitions
per Assembly. Three other examples reported outdated data. One failed.
The NIST MTC example exposed the danger of partial success. Only two
components transferred out of 36 and the adapter rejected the result.

The converter contract exercised four F3D examples (`combine_tools_n1`,
`extrude_to_plane_below_plus2`, `mirror_remove`, `region_A`) and
`INV_nist_ctc_01_asme1_2021.ipt`. All five produced solids, saved and
regenerated. The second and fourth F3D examples recovered a native
extrusion. No independent Autodesk geometry comparison was performed.
These are small, selected fixtures. Do not extrapolate success rates.

Use `zima_cpp_import_model_contract_tests --check-converter <file>` with
each local F3D or IPT fixture or with `cpp/tests/fixtures/import/duct.ifc`.
This opt-in path starts the installed helpers. Ordinary CTest coverage
builds an independent prism, verifies recovery, reloads it and changes
the extrusion length without depending on optional converters.
