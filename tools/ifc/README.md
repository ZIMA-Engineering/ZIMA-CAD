# IFC coordination trial

## Bring a building into an Assembly

Install [IfcConvert 0.9.0post1](https://github.com/IfcOpenShell/IfcOpenShell/releases/tag/ifcconvert-0.9.0post1)
in its own directory as described in the [converter setup](../../doc/development/20261228-cad-interchange.md).
Open an Assembly and use **File → Import → IFC**. Each file becomes one
native component with one Body per transferred STEP product. Import separate
discipline or storey files to switch groups independently. Use the normal
component visibility and Body visibility controls. Save the generated Part
together with the Assembly. File import into a Part also works.

The adapter asks [IfcConvert](https://docs.ifcopenshell.org/ifcconvert.html)
to apply world coordinates and name products by GlobalId. A temporary XML
decomposition supplies site, building, storey, class and name when the ID
matches unambiguously. The GUID and representation number remain readable in
the imported name. Missing optional labels leave the original product name.
The original file path is retained for provenance. A rename can change a
label. Neither a label nor a face index provides a durable update key.

These Bodies retain measurable geometry but are excluded from material mass.
Do not modify a reference Body to create a manufactured part. Create the
manufactured geometry separately. The imported group is a snapshot with
ordinary editing permissions. There is no live update, dedicated read-only
mode, automatic BOM filtering or guarantee of authoring-system coordinates
beyond the evaluated object placements. Verify reference points and axes
before designing against a survey or geographically mapped project.

## Send technology only

`export_coordination.py` is an experimental tool outside the desktop menus.
Use a Python 3.12 environment with `ifcopenshell==0.9.0.post1` and its NumPy
dependency. The CAD executable and the Python process do not share an OCCT
runtime. Run from the repository root with a local job file and an unused
output path. The Python API creates IFC4 elements, [ports](https://docs.ifcopenshell.org/autoapi/ifcopenshell/api/system/add_port/index.html)
and [connections](https://docs.ifcopenshell.org/autoapi/ifcopenshell/api/system/connect_port/index.html).

```powershell
python tools/ifc/export_coordination.py project/job.json project/technology.ifc --cli build/cpp-windows-release/command-audit-runtime/zima-cad-cli.exe --config config/config.ini
python tools/ifc/test_export_coordination.py
```

Copy [example.json](example.json) next to the files being exported. The
example expects a 10 mm long annular Part called `SKETCH_CONCENTRIC_RING.prtz`.
Choose a unique project UUID once. Keep each occurrence ID and port ID
stable across deliveries. The job is an explicit export selection. Native
documents never depend on it. Use only saved, current models. Explicitly
regenerate the technology before exporting and check its visible components.
Select technology-only documents. An Assembly listed as one product exports
its entire visible snapshot as a single mesh, including any visible building.

| Field | Meaning |
| --- | --- |
| `source`, `id`, `class` | Native .prtz or .asmz relative to the job, unique occurrence identifier and IFC class |
| `representation` | Default `mesh` for coordination, or explicit `straight_pipe` for an eligible native pipe segment |
| `origin_mm`, `x`, `z` | Origin in the common project frame and perpendicular unit axes. Defaults are the identity frame. |
| `parameters` | List of allowed shared user-parameter keys to copy as text. Source document ID is always included. |
| `material` | Optional material label overriding the shared material parameter |
| `manufacturer`, `article` | Optional manufacturer and article number in `Pset_ManufacturerTypeInformation` |
| `system` | Named distribution system for distribution components |
| `ports` | Each entry has a unique ID, local origin in mm, outward unit Z and optional unit X. Supply X explicitly if the default would be parallel to Z. |
| `connections` | Ordered pairs of outlet and inlet IDs. A port can participate once. The tool checks system agreement, different owners, coincident origins to 0.000001 mm and opposite axes to 1e-8. |

| Product | IFC4 entity |
| --- | --- |
| Pipe | IfcPipeSegment |
| Elbow or tee | IfcPipeFitting |
| Valve | IfcValve |
| Sprinkler | IfcFireSuppressionTerminal |
| Beam | IfcBeam |
| Column | IfcColumn |
| Plate | IfcPlate |
| Weldment or grouped unit | IfcElementAssembly |
| Other explicit coordination object | IfcBuildingElementProxy |
| Connector, system and connection | IfcDistributionPort, IfcDistributionSystem and IfcRelConnectsPorts |

The example uses `straight_pipe`. This requires one valid one-sided
extrusion of two concentric circles sharing an origin point, with identity
Body and Feature frames, an internal XY profile and no draft. Native
`feature.get` and `sketch.entity.get` supply depth and radii. The tool
writes an IfcCircleHollowProfileDef and IfcExtrudedAreaSolid and rejects
off-axis, duplicate or incorrectly oriented end ports. An unsupported
profile fails this explicit request. Use a separate occurrence transform
to position or rotate the pipe.

For other products the tool uses `export.stl` and writes IFC4 triangulated
face sets with a limit of two million triangles per source. Reimport of
these meshes may produce many separate surface products. The tool reads
`document.parameters.get`, caches source data by path and representation
for the job, checks a reopened IFC file and creates a new destination.
Positions are independent of the mesh. Port origins and directions come from
the job. Reuse an ID only for the same object. Occurrence, system and port
GUIDs are deterministic for the project UUID. Relationship GUIDs may change.
Every exported file is self-contained.

## Evidence and limits

The [building fixture](../../cpp/tests/fixtures/import/duct.ifc) contains an
annular pipe and rectangular beam. World bounds in mm were (70, 150, 3000)
to (530, 250, 4200). Total volume was 7,737,212.343764 mm³. The native
contract checked the grouped file, paths, both identifiers, spatial labels,
regenerated analytical volume and zero material mass even at a nonzero density.

The export trial used two instances of a recovered ZIMA-CAD tube, one system
and one port connection. IfcOpenShell reopened the file, found both ports at
(100, 200, 3010) mm and world bounds (90, 190, 3000) to (110, 210, 3020) mm.
The schema and EXPRESS checks reported no errors. In the analytical case
IfcConvert generated two closed manifold solids. ZIMA-CAD imported, saved,
regenerated and exported them again. OCCT reported two valid solids with
volume 4,712.388980384482 mm³ versus 4,712.388980384691 mm³ before the
native round trip. The bounding coordinates were unchanged. The Python
tests cover both representations, placement, parameter selection and
rejection of incompatible port and identity edits.

Tessellated coordination output has finite chord error. It cannot certify
an analytical pipe diameter or the identity of an authoring face. Full BIM
property round trips, survey transforms, IFC clipping and openings across
vendors, native MEP conversion, Archicad, Revit and Tekla remain unverified.
