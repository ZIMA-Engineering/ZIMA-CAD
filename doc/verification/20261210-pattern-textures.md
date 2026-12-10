# Assembly Pattern appearance investigation

## Report and reproduced cause

The user reported that patterned panel subassemblies became white while their
source components retained a wood appearance. A native regression reproduced
the missing appearance on a calculated multi-source Pattern. A single-source
Part Pattern passed the same query.

`Workspace::derived_source_path` removed the virtual Pattern instance and chose
the primary source, but did not consume the additional source-occurrence wrapper
that multi-source copies persist. Consequently appearance lookup rejected valid
leaf paths. The repair follows the explicitly selected source branch before
removing virtual wrappers. Nested snapshots already retain the information; this
repair does not change document formats, placement solving or source ownership.

An independent framebuffer comparison then found a second defect. Copy geometry
already contains the Pattern transform, but its structural virtual occurrence
does not carry that transform as placement. Applying the ordinary occurrence
inverse therefore leaves the texture in the wrong coordinate system. The
appearance-only frame resolver now composes the persisted Pattern/Mirror
equations with source and owner placements. It reads authoritative open source
documents or the already loaded native Assembly cache without geometry
calculation, file loading or changes to the shared placement solver.

## Verification

The focused native suite initially failed with a missing appearance at
`Pattern / copy-x1-y0-z0 / board-0`. After the source-resolution repair, the
extended suite passed 891 leaf checks covering:

- Linear and circular Patterns of one or two Parts, one or two subassemblies,
  and a mixed Part/subassembly selection.
- Source Body textures, distinct occurrence overrides and face groups.
- Pattern of Pattern, multi-source Pattern including another Pattern,
  multi-source Mirror of Pattern, and Pattern of that Mirror.
- Count/spacing edits, excluded copies, Undo/Redo, native save/reopen, repeated
  nested owners with closed source documents, and unsaved source appearance edits.
- Exact source-file and source-occurrence resolution; appearance queries do not
  change document revisions/generations or invoke body calculation.

The final native run also passed activation and stale-path rejection. Independent
triangle-centroid witnesses map back to the same source-local coordinates within
1e-7 mm; tessellation is only a verification witness, not the frame definition.
The surrounding appearance suite passed its existing shared-packet,
source-authority, grouped-edit and persistence checks.

The Windows GUI contract passed in 12.419 s on an isolated desktop. It created a
multi-source subassembly Pattern and a Pattern of that Pattern, edited the first
Pattern to circular, and exercised Properties Cancel, unchanged OK, Undo/Redo
and native save/reopen. All seven framebuffer comparisons exactly matched
independently constructed UV transforms. Appearance-only comparisons and
unchanged Properties did not calculate Bodies or upload another mesh. One image
upload served all live copies; reopening correctly uploaded the released image
once again. These timings describe this fixture, not a general speedup.

Final packaged execution and Linux execution remain pending; the development
results above are not claims about them.

Local evidence: `build/verification/pattern-textures-before.log`,
`pattern-textures-fixed.log`, `pattern-textures-final-native.log`, and
`pattern-textures-ui-final-1210/` (images, executable hash and process receipt).

## Start-template report

The pinned Windows shortcut targeted the older clean `2026120904` executable
in `build/cpp-windows-release`, while `zima-cad.bat` selected the newer local
`command-audit-runtime` build. The older CLI reproduced
`Unsupported ZIMA-CAD Part document format` with the current start Part; the
newer CLI created both Part and Assembly successfully with the same configuration.

The shortcut was backed up and pointed to the current local executable with the
repository working directory. The five-language millimetre New Document GUI
contract then passed against the committed release-stage factory templates.
Final acceptance must repeat both millimetre and inch New Document GUI contracts
using the packaged executable and its own factory data.

Local evidence: `build/verification/start-template-report-1210/` and
`build/verification/start-templates-local-mm-1210/`.

## Localization and scope

No new user-visible text is introduced by the appearance repair. Development
verification messages are English. The existing missing-source validation is
reused. Catalog validation passed for all five languages (6,043 keys and 5,576
source calls). The existing texture GUI contract also passed in 8.360 s,
including repeated nested inverse frames, active-Part appearance editing,
Cancel, unchanged OK, repeated Undo/Redo and Light/Dark/Light preset selection.
Its first isolated run lacked factory textures; after providing the committed
factory assets it passed without a product-code change. Final release tests
remain required.
