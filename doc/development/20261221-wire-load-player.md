# Nodal force histories in member FEM

## Using the player

Open [Arch-Bridge.prtz](../../www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz), activate **3D frame 1** in FEM, calculate the study and choose **Load history**. Choose **Split along Z**. The first example applies load to both sides of the deck. The second study has forces on only one side and therefore cannot be split across Z.

The initial program for a split study ramps up to its original force distribution at 1 s. It transfers the full sum to A at 2 s and to B at 3 s, then unloads both groups at 4 s. The single-group preset ramps to the original forces at 1 s and unloads at 2 s. A preset is an editable example. It does not infer a real operating cycle.

- Each group has an independent list of `time=force` pairs in seconds and newtons. Separate pairs with semicolons. Decimal points and decimal commas work. Start at zero and use strictly increasing times. The combined grid accepts 2 to 512 distinct times over 0.001 to 86400 s.
- A force is the signed sum of the **magnitudes** assigned to the group. It is not the resultant of nonparallel forces. The player divides the input among existing forces in proportion to their original magnitudes. Negative values reverse their directions. A single time sample represents a constant.
- The split lies halfway between the extreme loaded node coordinates along the selected global axis. Nodes on the split belong to A. Hidden force glyphs still participate. Only axes that separate loaded nodes beyond the solver tolerance are offered.
- The player interpolates linearly on each input grid and holds the last value of a shorter history. Continuous repeat requires equal start and end values in every group. A copied Mechanisms force history starting at zero seconds can fill either field. The copy transfers the knots. The player controls repetition for both groups together.
- Drag the plot cursor or the slider to pause and seek. **Stop** returns to the start. Readouts show the largest absolute Y displacement and largest displacement norm over the authored nodes. These maxima can occur at different nodes. Display magnification affects geometry only.
- Colors use the maximum absolute axial stress across the entire program. For curved members the axial force is the existing mid-arc value. Show node numbers and force signs when inspecting individual members. MP4 export captures the model view, including the stress legend and time, at 30 fps for programs lasting 0.3 to 30 s.
- **OK** retains the current program and preview settings in the active study session. **Cancel** discards the draft. Both return to the ordinary static result. A study input change or leaving the study retires the program. There is no new persisted field, document modification or Undo transaction.

## Model and implementation

The loaded truss or frame is treated as a sequence of linear static equilibria on a fixed mesh. Time specifies the loads only. Inertia, damping, resonance, buckling, geometric nonlinearity and contact are outside this model.

For each group, the existing solver calculates the response to its normalized nodal force distribution at 1 N. A separate constant response includes any applied moments and thermal strains. Those inputs are cleared in the force-only solves. Within a group configuration the same basis is reused when editing times, seeking and exporting.

The player combines signed displacements, rotations, support reactions, member axial forces, both end moments and refined arc fields before deriving magnitudes and display colors. Between adjacent times in the union of the two knot grids each field is affine. The norm of an affine vector is convex, so checking the knots suffices for the program maximum of each sampled magnitude. The existing display fit samples bending between nodes. This is a framing aid, not an exact continuum deflection extremum.

## Verification

The native arch test compares the combined response with independent direct solves at 13 instants, including intermediate samples, zero, sign reversal and a repeated cycle. It also checks equilibrium and an independent combination of uniform and eccentric studies. A heated bridge with a nodal moment checks that constant loads persist at zero and reversed force. A separate two-bar truss checks oblique and opposing loads against analytical reactions and extension.

On the example bridge, splitting 100 kN evenly gives a maximum nodal Y displacement magnitude of 1.33387 mm. Applying all 100 kN to A gives 2.41696 mm and applying it to B gives 2.41835 mm. These comparisons verify the load combination on the chosen model. They do not establish structural adequacy.

The Windows UI contract uses an isolated copy, actual toolbar actions, a chart click, the slider, timer controls, signed input from Mechanisms, unequal knot grids, invalid times, label visibility, fixed stress colors, Cancel and session-only confirmation. Set `ZIMA_VERIFY_WIRE_VIDEO=1` for the additional save-dialog and MP4 decoding check. The temporary export must play for four seconds with distinct frames and return to the paused pose and camera.
