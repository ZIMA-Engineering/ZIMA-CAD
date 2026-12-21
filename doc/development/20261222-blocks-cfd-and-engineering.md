# Part blocks, CFD studies and engineering tables

## Document compatibility

Part envelope 70 and payload 93 store block membership and optional source
identity, the rolled-sheet transition tab and CFD study definitions. Assembly
envelope 62 and payload 76 add CFD studies after the gear placement change.
Readers initialize older documents in memory. The original file changes only
on explicit save. The v9 reference fixtures are in cpp/tests/fixtures/native-v9.
The two units of START_PART, START_SKELETON and START_ASSEMBLY and all four
factory FORM definitions were processed with the native tools.

## Inserting a Part block

Select a Part source containing an independent first material Body. The
Block placement uses the shared Origin and reference editor. A block replays
the Body history in order. A subtractive member can remove material from
the host even outside the material added by earlier members. The insertion
has its own identities. An optional source link permits an explicit
Regenerate to refresh the block from an open document or saved source.
Switching windows does not refresh it. An inaccessible linked document
leaves a repairable reference and its last position.

Explode removes the source association and exposes the members as local
features. A local anchor preserves their placement. Dependent Bodies and
nested blocks are outside this first implementation.

The factory example under config/lib/01-ZIMA-CAD/03-BLOCKS uses a simple
unfilleted hook and a subtractive slot. X = 0 is the mating plane. The hook
is 6 mm wide, 1.5 mm thick at the root and extends 11 mm. The slot is
6.4 mm wide and spans x = 7.8 to 11.2 mm in the second wall. The slot
Part uses the block_operation parameter SUBTRACT on its single tool.
These are editable design examples. No resin, molding tolerance, fatigue
life or permissible strain has been qualified.

## CFD

The document Tree owns named 2D section, 3D wing and tunnel studies.
The CFD workspace changes the right toolbar. Opening a study restores
its input selection and settings. OK saves a definition, Cancel discards
changes, and an unchanged edit creates no transaction. Delete, Undo and
Redo use the document history. Results are recomputed on request. Source
changes should be reviewed before running a study again.

## Engineering library

The stock generator adds the editable relation material = material.name
to the 450 factory stock documents. The verification changes the grade
in memory, checks physical mass at document precision, saves, reopens
and compares authored history and relations.

The 58 generated fastener Parts in 44 directories have 747 Family Table
rows. The original 964 individual files remain available. Of those, 738
matched the generic through the tested dimensions. The other 226
remain individual choices. Some sizes change a recess or another feature
that cannot be derived from the same dimensional row. Three M8 socket
head families also include 40, 45 and 50 mm shanks. Volume increments
use the additional plain shaft area. The generator checks volume, mass
and thread designation again after reopening. Matching these scalars
does not establish equality of all surfaces or conformity to a standard.

The Mechanics centre-hole action reuses the Opening editor. Choose an
axis and an end face, then a size. Manual size edits switch to Custom.
The [ISO 6411](https://www.iso.org/standard/12753.html) type A entries
use the nominal 60° pilot and mouth diameters. Drilling depth is editable.
The 90° and threaded entries are workshop presets. The single cone does
not reproduce a DIN 332-2 relief. The three Technology pages include
section diagrams and source links. Rebuild them with tools/generate-centre-holes.py.

## Verification scope

The Windows tests cover the two factory blocks, add and subtract in the
host, a translated insertion, source edits before save, explicit update,
missing source, explode, persistence and history. The GUI test also
enters a whole Origin, reopens Properties and cancels. See the separate
[transition tab note](20261221-transition-tab.md) for blank limitations.
No Linux or macOS build was run.
