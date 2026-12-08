# Imported geometry: Transform to origin

Status: requested and behavior confirmed by the user on 2026-12-08; not implemented.
The immediate priority remains the repaired Windows binary for the GP10 robot.

The user first positions and rotates an imported STEP feature so that meaningful
geometry lies at the owning Body origin. A Tree context action, provisionally
named **Transform to origin**, then incorporates that existing placement into
the import's exact stored geometry and gives the import an identity placement
relative to its owning Body. The visible geometry must remain stationary.
This avoids constructing additional helper geometry for every imported part.

The operation must preserve exact curves and surfaces, stable topology/reference
identity, appearance, and downstream Sketch references and material features,
including holes. It must remain an ordinary reversible transaction, with
save/reopen and Undo/Redo verification. It must not move the owning Body, modify
the external STEP source, or bake display tessellation into the CAD geometry.

Before implementation, trace the imported BRep, topology bindings, placement
references and downstream dependency lifecycle. Reuse the current native
document representation if it can express this operation. Any necessary change
to the protected shared placement or native-format contracts requires its
separate agreed scope. Localize the final context action and explanatory text
in Czech, English, German, French and Russian.
