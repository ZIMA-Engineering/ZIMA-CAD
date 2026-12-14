# Future native CAD import scope

## User intent

On 2026-12-10 the user requested gradual support for importing Pro/ENGINEER /
Creo, FreeCAD, MitCAD and SolidCraft documents. The intended result is an
editable ZIMA-CAD model: translate the source construction semantics into
ZIMA-CAD Sketches, features, parameters and dependencies where supported.
Differences between the applications' modeling workflows require explicit
semantic mappings, not merely copying their trees or displaying a final solid.

This is subsequent work. It does not expand the current Windows 2026121001
repair release or authorize a new native ZIMA-CAD format change.

## Code ownership

The user explicitly requested separation from native ZIMA-CAD modeling code.
Extend the existing `cpp/modules/interchange` boundary with distinct format
adapters for Creo, FreeCAD, MitCAD and SolidCraft and their own fixtures/tests.
Keep foreign container parsing, version rules and source-specific semantics in
those adapters. A separate translation layer maps their decoded construction
description into ordinary ZIMA-CAD operations and document definitions.
The native modeling core must not depend on foreign file structures. Reuse its
existing geometry and history implementations rather than duplicating them in
an importer. Keep Windows and Linux on the same C++ implementation.

## Pro/ENGINEER and Creo investigation

The [legacy Neutral reader proposal](20261214-proe-neutral-reader.md) describes
the first read-only inventory, geometry and history evidence, assembly transforms
and proposed fixtures for Wildfire exports.

The user has many older Pro/ENGINEER models. Use isolated copies and preserve
their originals. Start with small known constructions, then representative
production models. Classify source versions explicitly; similar behavior in
newer Creo does not establish binary-format or feature-definition compatibility.

PTC documents Neutral (`.neu`) as a text exchange format for Part geometry,
Assembly structure and placement, properties, parameters and entity IDs.
Parameter metadata is not evidence that complete driving Sketch constraints,
Relations and replayable feature history survive export. Assess that separately.
For richer design definitions, investigate a source-side Creo TOOLKIT exporter
and its feature element trees, Sketch sections and dimensions. Verify supported
source releases and deployment requirements before selecting that route.

The earlier chat "Hledání opensource převaděče" referred to
[CADmpeg](https://github.com/cadmpeg/cadmpeg). Its
[current support profile](https://github.com/cadmpeg/cadmpeg/blob/main/docs/format-support.md)
declares Creo `.prt` at L1 (container/structure access), with FreeCAD and SolidCraft
at L5 and remaining design-transfer gaps. These are upstream declarations,
not verification on the user's models or evidence of complete parametric import.
MitCAD coverage has not been investigated.

PTC references:

- [Part and Assembly Neutral files](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Part_and_Assembly_Neutral_Files.html)
- [Neutral data exchange](https://support.ptc.com/help/creo/creo_pma/r12/usascii/data_exchange/interface/About_Export_to_Neutral_Format.html)
- [Element trees for sketched features](https://support.ptc.com/help/creo_toolkit/protoolkit_plus/usascii/creo_toolkit/user_guide/Element_Tree_for_Sketched_Features.html)

## Acceptance direction

For each supported source operation, compare exact geometry and units, preserve
reference identity and selected sides, and test multiple dimension edits and
regenerations after conversion. Include native save/reopen and Undo/Redo.
Assembly tests must preserve immediate ownership and repeated occurrences.
Report unsupported features and incomplete dependencies explicitly; a matching
initial shape alone does not establish a successful parametric conversion.
Record any separately accepted geometry-only imports distinctly from translated
editable history. Persist required results in ordinary native ZIMA-CAD files.
