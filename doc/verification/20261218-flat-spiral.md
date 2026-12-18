# Flat spiral and angular Body flexibility

Windows Release checks on 2026-12-18 used a separate executable in the
development runtime. Linux was not built or tested.

## Teaching model

Run zima_create_spring_examples with the --spiral option and a scratch
output directory. The generator creates SPRING-FLAT-SPIRAL.prtz only.
The authored section measures 0.6 × 5 mm. The spiral covers 4.25 turns
from 10 to 22.75 mm radius. Both straight ends (4 and 6 mm) join the
spiral through 1.5 mm tangent bends.

The test integrates the Archimedean centerline independently, adds the
two circular arcs and straight legs, and compares it with Straighten at
coefficient 1. The calculated developed length was 452.075872072 mm,
compared with 452.075952935 mm analytically. The absolute difference was
below 0.000081 mm at 0.0001 mm sweep tolerance. The calculated blank volume
was 1356.22761621611 mm³. One valid connected solid, the same nominal
volume, stored attachments and limits survived save, cached reopen and
cold regeneration. The test applied Straighten and Restore Shape through
workspace commands, then repeated the motion checks after Undo and Redo.

The sample exercises both signs, the fixed exterior and moving interior,
and exact zero reset. The prepared display has 1650 vertices. Three mouse
drags to the upper limit in the saved-file GUI check matched the native
preview without rebuilding the complete material scene. Median drag and
framebuffer readback time was 5.91 ms on this workstation. The preview
uses angular interpolation with zero slope at each terminal radius.
This test does not certify physical spring behavior.

## Regression scope

- Helical sweep, solid straightening, flexibility, flexibility definition,
  Body flexibility, flexibility command and translation CTest contracts passed.
  The spiral cases check both winding directions with and without legs,
  tangency and H-Curve versus H-Sweep endpoints.
- The H-Sweep GUI check exercised both trajectory types and both feature
  modes. Saved spiral properties and flexibility settings reopened in all
  seven languages. Unchanged OK preserved the document, revision and
  calculation count. The endpoint also accepted a dependent Sketch.
- All six start templates were rewritten and reopened on isolated copies.
  Their hashes matched the tracked files. GUI creation passed with both
  millimetre and inch templates. The version 9 Part, bolt and Assembly
  fixtures retained their data on native round trip.
- A scan of 5314 native Part and Part-derived library files identified one
  existing helical model, GP10/DQDQWD.prtz. It passed calculation, save and
  reopen on a copy, as did the version 9 bolt and the compression, extension
  and leaf examples. The new example passed the same history and geometry
  checks. The unlisted legacy SPRING.prtz uses pre-v9 Part format 58.
- The requested ZE0176 project directory was absent. The available backup
  matched all 11 manifest hashes. Four Part copies at format 50 and one
  Assembly copy at format 37 were rejected as pre-v9. No newer project
  revision was verified. Neither the backup nor project originals changed.
