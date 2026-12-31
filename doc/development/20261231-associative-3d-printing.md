# Associative 3D printing in ZIMA-CAD

Design proposal, 2026-12-31. The first demonstration targets a single-nozzle
filament printer. No new native file data or printer control is implemented
by this proposal.

## What belongs where

* **Part and CAM** own the print job. Select a native Body by identity and
  orient it on the bed. The job needs the source identity, the build transform,
  the material and process settings, the machine profile and the generated
  G-code. Keep enough profile data to regenerate independently of the library
  machine. Agree the native storage contract before implementing it.
* **Mechanisms** owns the optional machine simulation. Build the printer as
  a normal library Assembly with joints, drives, travel limits, the bed
  coordinate system and the nozzle tip. Bind motion by stable identities.
  Keep the machine's geometry and motion definition in its own Assembly.
  Reuse [motion programs](20261216-mechanism-program.md) and their transient
  playback. Exiting simulation restores the construction pose.
* **The printer connection** is optional. Start with read-only observation.
  The local job must work without a connected device, a cloud account or an
  installed machine Assembly.

## Calculation and playback

1. Reuse the published Body and author the job in CAM. An explicit calculation
   intersects the Body with layer planes at a declared tolerance, builds closed
   contours and holes, and generates walls, fill, support, travel and extrusion.
   The existing [CAM program](../../cpp/modules/cam/include/zima/cam/program.hpp)
   provides units, motion and block concepts. Additive paths also need extrusion
   state, retraction, layer identity and thermal commands.
2. Keep the calculated result tied to its exact source revision and settings.
   On a relevant edit, retain the previous preview with an out-of-date status.
   Require explicit recalculation before exporting current machine code.
   Tab activation and switching machine visibility should do no slicing.
3. Use a single timed nozzle path relative to the bed. Draw the deposited
   material in bed coordinates. A moving bed carries the workpiece with it.
   Travel moves leave no material. A machine profile supplies firmware dialect,
   units, motion and extrusion modes, axis limits, homing and tool offsets.
4. Load the library Assembly only for machine playback. Map the commanded
   nozzle-to-bed transform to its drives. Verify the resulting relative pose
   against the path. If an axis binding is lost, keep layer playback available
   and report the unsupported machine preview. Never bake printer solids into
   the Part. A machine drawing or mesh alone cannot define control parameters.

## Connecting firmware

For a Prusa prototype, [PrusaLink's status schema](https://github.com/prusa3d/Prusa-Link-Web/blob/master/spec/openapi.yaml#L1245-L1255)
limits X and Y reports to stationary periods. [Buddy firmware](https://help.prusa3d.com/article/buddy-firmware-specific-g-code-commands_633112)
also documents a position query. Check the actual firmware version, timestamps
and response semantics on the chosen machine. Keep programmed position,
controller-reported position and independent measurements distinct. A delayed
status report cannot verify continuous motion or physical clearance.

## First demonstration

Change a dimension on a bracket, regenerate and compare two layer sections.
Scrub the program once with the printer library unavailable, then show the same
job on a moving machine. Check that the part follows the bed, that the nozzle
tip follows the commanded path and that the program stays identical when the
machine display is toggled. Test pause, seek, reset, invalid travel, a missing
assembly, a lost Body reference, save/reopen and Undo/Redo. Keep the first
demonstration offline.
