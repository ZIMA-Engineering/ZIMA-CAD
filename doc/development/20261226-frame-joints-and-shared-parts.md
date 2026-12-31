# Frame joints and shared Parts

## Design and editing

Two straight branches on the same side of one continuous rail form a V joint. The rail stays continuous. Each leg stops at the nearer of the rail contact plane and the width-weighted mitre plane shared with the other leg. The rail clearance is the joint gap. Each leg takes half that gap at the mutual mitre. The opposite end can still have an editable circular cut. The existing corner and inside brace rules remain in use.

An individual position accepts roll in degrees. The common quarter-turn control still sets the entire frame to 0° or 90°. The normal trim remains the default at T and cross joints. **Trim by section** gives a branch its own nonnegative clearance. A straight support produces a subtractive extrusion, an arched support a subtractive revolution. The tool uses the outer circle of a tube or the closed polygon of the stock sketch. Parallel offsets meet at mitred vertices. Invalid offsets can require a smaller gap. The lightweight wire preview uses an envelope for open sections. The exact stock cut is calculated on confirmation.

Each frame position retains its design section, corrections and joint solution. An assigned copy substitutes a shared Part at that site. Explicit orientation may deliberately leave a gap or an overlap. Detaching restores the local design with a separate Part. Turning or detaching a copy leaves a subsequently drilled original intact. Other geometric edits retain the existing changed-source guard.

On dissolution the occurrences remain independently placed. Activating a copy, editing a local feature and changing ordinary dimensions keep the selected occurrence. Opening Properties for a feature with an Assembly reference uses the exact dependent occurrence saved on that feature. This also applies to a repeated Part outside a frame. A second occurrence can own that reference even when another occurrence appears first in the Tree.

The open Assembly is authoritative. When opening Properties from a standalone Part, the desktop can locate a saved Assembly in the Part directory, its parent or the working directory. It verifies the Assembly ID, the occurrence chain and the dependent Part ID. A missing, suppressed or ambiguous context leaves the local definition available for repair. Navigation adds no dependency, changes no native format and does not regenerate the Assembly.

Renaming a generated Part through the normal file rename command updates both occurrence paths and matching frame source stamps. A stamp that was stale before the rename stays stale. Rebuilding a member preserves the same Part file and document ID. Frame edits use the ordinary linked document history and Assembly Save. New files are created beside the Assembly. See [Frame structure](20261225-frame-structure.md).

## Storage and verification

Assembly payload 82 (outer version 68) adds optional roll, per-end profile clearance, explicit copy orientation and dissolved copy origin IDs. Payload 81 reads with its existing quarter-turn flag and standard trim. Both start assemblies were converted with the native writer. The Part and Drawing formats are unchanged. Older readers may reject newly saved assemblies.

Windows Release verification on 2026-12-26 included the following checks.

- Native storage, frame layout, point/profile and file rename suites passed. Checks include reversing segment direction, swapping branch order, unequal widths, roll, contact and clearance equations, reloaded solid volumes, and offset cutters for IPN, IPE, HEA, HEB, HEM, UPN, UPE, EA, UA and T stock.
- A renamed shared RHS retained its UTF-8 filename after a length edit. An off-centre through hole removed the expected volume. Four orientations moved the hole with the Part and detaching restored an undrilled member.
- The frame GUI suite passed in seven languages. It exercised unchanged confirmation, the two-step failure path, pairing and removal, regeneration, dissolution and undo. One run measured 243 ms for explicit regeneration of the changed fixture and 55 ms for the unchanged repeat. The UI and translation contracts and both start template unit systems passed.
- Isolated copies of the saved six-member skeleton repaired the existing unresolved RHS 60 × 20 × 2 frame. Further runs added a seventh brace into the lower corner and exercised a 17° branch with 0.75 mm clearance against the arch. Each run checked native reopen, Part evaluation, regeneration and undo/redo. A separate Tree test opened both feature and plane editors through a dissolved copy and repeated feature editing after original removal.
- The available ZE0176 backup has assembly payload 49 (outer 37), below the supported conversion range. Its skeleton and G92K1-100 sources were inventoried and the isolated input hashes checked. No native migration or regeneration of that project was possible. The original project and user skeleton were left untouched.
- The standalone Body Sketch origin visibility check failed on both the previous and updated Windows executables. Linux was not run.
