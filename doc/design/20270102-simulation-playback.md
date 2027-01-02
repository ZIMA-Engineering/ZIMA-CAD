# Standalone simulation playback

**Status** — Proposed interchange format and acceptance criteria. No file
association or native document dependency is introduced by this design.

## Workflow

1. Pick a machine from the CAM library. Its native Assembly owns the links,
   guides and motion limits. A machine profile maps named axes and tracked
   frames to stable occurrence and reference IDs. Resolve these once when
   preparing the study. Report missing or ambiguous links before export.
2. The study generates the motion. Record the solved poses and display
   geometry in a self-contained `.simz` file. The editable Part or Assembly
   remains independent of this export.
3. Give the File Manager a simulation icon, a SIMZ filter and an inexpensive
   thumbnail with duration, machine name and study type. Double-click opens
   an independent playback tab with Play, Pause, Stop, previous/next event,
   speed, scrubbing and a choice of tracked frame. Opening or playing a
   recording never sends commands to hardware.

## Belt or chain driving a carriage

Select a pitch circle or a pulley with known pitch diameter, then a carriage.
Reuse its unique linear guide and existing travel limits. If several guides
qualify, ask for the guide. Preview positive motion and allow reversal because
travel limits do not identify the belt run. Store the direction and the two
zero positions together with the references.

For a signed angular change in radians, use
`x = x0 + sign * (theta - theta0) * pitchDiameter / 2`. For toothed drives
use `pitchDiameter = toothCount * pitch / pi`. A 20-tooth pulley with a
2 mm pitch moves the carriage 40 mm per revolution. A smooth belt uses
the effective running diameter. Chain travel is a mean, no-slip model.
Solve in either direction and report incompatible limits or redundant drives.
Do not silently clamp one end of the constraint.

For printing, track the nozzle **relative to the bed**. For poses mapping
local coordinates into machine space, the measured pose is
`inverse(machineFromBed) * machineFromTip`. Compare that pose with the
requested toolpath in bed coordinates. This works when the bed moves.

## Proposed version 1

Use ZIP with UTF-8 filenames and a small UTF-8 `manifest.json`. Store
independently seekable binary chunks without additional compression when
streaming is important. Use integer microseconds, millimetres, radians,
right-handed frames and little-endian arrays. A minimum manifest could be

```json
{
  "format": "zima-simulation",
  "version": 1,
  "kind": "print",
  "name": "Printer 1",
  "durationUs": 1000000,
  "thumbnail": "preview.png",
  "nodes": [
    {"id": "bed", "mesh": "mesh/0.bin"},
    {"id": "tip", "mesh": "mesh/1.bin"}
  ],
  "tracks": [{"frame": "tip", "relativeTo": "bed"}],
  "chunks": [{"startUs": 0, "endUs": 1000000, "path": "motion/0.bin"}],
  "events": [{"timeUs": 1000000, "name": "finished"}]
}
```

- Mesh entries have two uint32 counts (vertices, triangles), float32 XYZ
  positions relative to the node, then uint32 triangle index triples. Multiple
  nodes may share a mesh. Upload each mesh once.
- A motion chunk starts with a uint32 sample count. Each sample stores an
  int64 timestamp followed by one translation (three float64 values) and
  unit quaternion (four float64 values in XYZW order) per node in manifest
  order, relative to the recording origin. Include boundary poses in both
  adjacent chunks. Interpolate translation linearly and rotations by shortest
  arc. Subdivide full revolutions before recording to retain winding.
- Optional print paths use a separate indexed stream of timed line segments
  in bed coordinates with width, layer height, travel/deposition flag and
  material index. Draw deposited segments up to playback time using GPU
  buffers. Seeking backward changes the visible range. No per-layer solids
  or CAD recalculation are required.
- Bound entry sizes and counts before allocation. Reject duplicate names,
  external paths, invalid indices, nonfinite transforms, broken time ranges,
  unresolved node IDs and unsupported major versions. Read the manifest and
  thumbnail alone for folder browsing.

## First acceptance checks

Reopen a recording on another PC without the authoring documents. Check
scrubbing across a chunk boundary, reversed travel, an out-of-range move,
moving-bed coordinates and a partially printed layer. Measure folder listing,
startup, memory, frame time and seek latency with a long print. For a future
farm or production line, give each instance an independent world placement
and start time. A named completion event can start another instance. Verify
that two instances share immutable buffers and keep separate clocks.
