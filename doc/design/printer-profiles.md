# Offline printer profiles

A machine profile connects a native Assembly to the 3D printing workspace.
In Global settings, check the CAM machine library. Create a folder beneath
its `3D Printer` directory. Put the root `.asmz` and a UTF-8
`printer.motion.json` in the same folder. Keep the Assembly's own native
dependencies intact. A Part can reopen without this library. Motion playback
requires the matching local profile and machine.

## Authoring

1. Set up the moving groups in the Assembly. Drive each axis through a
   mechanism owned by its immediate Assembly. Create one tracking point at
   the nozzle tip and another at the centre of the usable bed on its top face.
   Align the work frame with the print axes.
2. Copy the following example. Replace each placeholder with a stable native
   ID from the machine. A path lists occurrence IDs from the root to the
   owning Assembly. An empty path refers to the root. Use mechanism IDs
   and point IDs in their owning documents. Display names can change.
3. Set a unique profile ID and an Assembly filename. The filename must be
   local, with no directory components. The label is for display.
   The machine library scans regular `*.motion.json` files up to 64 KiB.
   Duplicate IDs are excluded.
4. Set `volume` in millimetres in X, Y, Z order. Use the reachable centred
   rectangular workspace, including the usable tool travel. List the
   supported filament names in `filaments`. Existing motion profiles without
   these fields use a 160 × 112 × 100 mm test envelope and PLA.
5. Check the motion in the player with a small test Part. ZC checks the
   corners of the configured envelope before playback. Inspect axis travel,
   tool and bed motion, and the work origin. This check covers kinematics
   only. It cannot certify clearances, temperatures or firmware behaviour.

```json
{
  "id": "bench-cartesian",
  "name": "Cartesian test rig",
  "assembly": "Printer.asmz",
  "volume": [160, 112, 100],
  "filaments": ["PLA", "PETG"],
  "tool": {"path": ["x-carriage"], "point": "nozzle-tip"},
  "work": {"path": ["bed"], "point": "bed-centre"},
  "drives": [
    {"path": ["x-carriage"], "mechanism": "x-drive", "gain": [1, 0, 0], "offset": 0},
    {"path": ["bed"], "mechanism": "y-drive", "gain": [0, -1, 0], "offset": 0},
    {"path": [], "mechanism": "z-drive", "gain": [0, 0, 1], "offset": 0}
  ]
}
```

The planner measures XY from the lower left. Each drive receives the dot
product of its gain vector with the nozzle position relative to the centre
of the bed plus its own offset. A moving bed generally has negative gain
along its travel axis. Express the result in the native drive's units.
Two linked gantries can use two entries with the same gain.

## Settings and calculation

Select a printer on the print study before placing the bed. The study stores
the profile ID, working envelope, layer height, infill and feed percentage.
Each new simulation takes a copy. Existing simulations keep their own setup.
A change to the profile on disk requires confirming the printer settings to
adopt a different envelope. A smaller available envelope blocks calculation
with obsolete limits. Assign one compatible filament for the entire study.
Changing printers preserves the material until the user replaces it.

Create simulation calculates the paths. Select a saved simulation and use
Calculate to refresh an unavailable result. The player and Export use the
same current calculation. Geometry, placement, selected Bodies, material
and print settings must still match. Only the built-in ZC Print 01 prototype
has a G-code writer, for PLA, a 0.4 mm nozzle and 1.75 mm filament.
Motion profiles are for offline simulation. A machine-specific postprocessor
and hardware verification are separate work.
