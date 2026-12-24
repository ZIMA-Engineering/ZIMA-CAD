# Insert into Body

The command operates on the active editable Body. The input is one published
Body from a native Part or a weld-connected set of immediate Part occurrences
from an Assembly. The latter is anchored to a weld ID. Each end resolves
through the owning occurrence, source document and resulting Body. A new
source choice belongs to the insertion. Later editing uses the ordinary
imported feature placement and combine controls.

Selection uses published wires. Confirmation constructs a private exact
solid, retaining unambiguous source topology bindings. A split without a
unique descendant loses that binding. Solid joints include their deposits.
Spot-only interfaces keep separate sheet solids and local contact discs.
An explicit Part regeneration reloads the selection, with open sources
taking priority. The source Assembly must itself have a current calculation.
Source failure aborts the refresh and leaves the previous published state.
Unrelated tab changes do not initiate regeneration.

The native Part format is 73 (payload 96). Previous STEP features remain
independent frozen imports. The new optional stock record includes the
source document and selection, original material regions, joint interfaces
and calculated surviving region volumes. All exact geometry needed for the
published state is stored inside the Part. The source is required for refresh.
On a machining change the calculation retains the affected Body boundaries,
subtracts pre-existing material and clips source regions at removing steps.
Refilling a machined area uses the receiving material. Static Part FEM
partitions its private input and transfers loads through the retained
interfaces. Thermal analysis of inserted stock is unavailable.

## Windows verification

- The linked block test covers navigation, unsaved source edits, regeneration,
  direct and indirect dependency cycles, loss and restoration of a source,
  Undo/Redo, save and reopen, subtraction and refill. The final material
  volumes are 960 mm³ at 7850 kg/m³ and 72 mm³ at 2700 kg/m³.
- All four native welding examples were inserted and regenerated. The lap
  joint has two solids and four spots. The mitred frame, tee and table
  each form one solid. After reopening, the lap tensile reaction was
  −100 N and the frame support reaction was 238.303 N under the example
  loads. These are linear static equilibrium checks.
- The GUI test selects a scaled Body, cancels and then confirms, checks the
  8000 mm³ result in the existing Body and reopens without a new transaction.
- Four Part and skeleton templates and four sheet forms were refreshed.
  Assembly templates were unchanged. Migration checks used 32 distinct
  historical blobs from ZC 9 releases, including Part, form, Assembly and
  Drawing documents. The retired pre-ZC 9 project archive was inventoried
  and a byte-verified copy preserved outside the source tree. No project
  files were migrated in place.

Linux builds, nested subassembly weld selection, nested mixed-material
stock and thermal analysis were outside this Windows verification.
